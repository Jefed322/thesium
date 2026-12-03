#include <QtTest>

#include "TextDiff.h"
#include "VersionStore.h"
#include "SyncManager.h"
#include "LocalSyncProvider.h"
#include "Collaboration.h"
#include "AppSettings.h"

#include <QSettings>
#include <QTemporaryDir>

using namespace paper;

class TestV3 : public QObject {
    Q_OBJECT

private slots:
    void diffDetectsAddRemove();
    void diffStatsAndHtml();
    void diffLargeFallback();
    void versionCreateListGet();
    void versionPruneAndRemove();
    void localSyncPushPull();
    void syncConflictDetection();
    void syncOfflineQueue();
    void collaborationInterface();
    void configSyncPersists();
};

void TestV3::diffDetectsAddRemove() {
    const QString oldText = QStringLiteral("第一行\n第二行\n第三行\n");
    const QString newText = QStringLiteral("第一行\n改过的第二行\n第三行\n新增行\n");
    const QVector<DiffLine> lines = TextDiff::diff(oldText, newText);
    const DiffStats s = TextDiff::stats(lines);
    QCOMPARE(s.removed, 1);
    QCOMPARE(s.added, 2);
    QVERIFY(s.context >= 2);
    // 校验可还原：Context + Removed 组成 old，Context + Added 组成 new
    QStringList oldLines;
    QStringList newLines;
    for (const DiffLine& l : lines) {
        if (l.type != DiffLineType::Added) oldLines << l.text;
        if (l.type != DiffLineType::Removed) newLines << l.text;
    }
    QCOMPARE(oldLines.join(QLatin1Char('\n')), oldText);
    QCOMPARE(newLines.join(QLatin1Char('\n')), newText);
}

void TestV3::diffStatsAndHtml() {
    const QVector<DiffLine> lines = TextDiff::diff(QStringLiteral("a\nb\n"),
                                                   QStringLiteral("a\nc\n"));
    const QString html = TextDiff::toHtml(lines);
    QVERIFY(html.contains(QStringLiteral("#e6ffed")));   // 新增底色
    QVERIFY(html.contains(QStringLiteral("#ffeef0")));   // 删除底色
    QVERIFY(html.contains(QStringLiteral("c")));
}

void TestV3::diffLargeFallback() {
    QString a;
    QString b;
    for (int i = 0; i < TextDiff::kMaxLcsLines + 10; ++i) {
        a += QStringLiteral("line %1\n").arg(i);
        b += (i == 5) ? QStringLiteral("changed\n") : QStringLiteral("line %1\n").arg(i);
    }
    const QVector<DiffLine> lines = TextDiff::diff(a, b);
    // 超阈值走整体替换：全部为 Added/Removed，无 Context
    const DiffStats s = TextDiff::stats(lines);
    QCOMPARE(s.context, 0);
    QVERIFY(s.added > 0);
    QVERIFY(s.removed > 0);
}

void TestV3::versionCreateListGet() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());
    const VersionRecord v1 = store.create(QStringLiteral("/proj/main.tex"),
                                          QStringLiteral("\\section{一}\n"), QStringLiteral("初稿"));
    const VersionRecord v2 = store.create(QStringLiteral("/proj/main.tex"),
                                          QStringLiteral("\\section{二}\n"), QStringLiteral("改标题"));
    QVERIFY(!v1.id.isEmpty());
    QVERIFY(!v2.id.isEmpty());
    QVERIFY(v2.id != v1.id);

    const QVector<VersionRecord> list = store.list(QStringLiteral("/proj/main.tex"));
    QCOMPARE(list.size(), 2);
    QCOMPARE(list.first().id, v2.id);  // 最新在前

    const VersionRecord loaded = store.get(QStringLiteral("/proj/main.tex"), v1.id);
    QCOMPARE(loaded.id, v1.id);
    QCOMPARE(loaded.source, QStringLiteral("\\section{一}\n"));
    QCOMPARE(loaded.label, QStringLiteral("初稿"));
}

void TestV3::versionPruneAndRemove() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());
    QVector<QString> ids;
    for (int i = 0; i < 5; ++i) {
        ids.append(store.create(QStringLiteral("doc.tex"),
                                QStringLiteral("v%1").arg(i), QString(), 3).id);
    }
    const QVector<VersionRecord> list = store.list(QStringLiteral("doc.tex"));
    QCOMPARE(list.size(), 3);                 // 保留最近 3 个
    // list() 只返回元信息；source 需按 id 单独 get()。
    QCOMPARE(store.get(QStringLiteral("doc.tex"), list.first().id).source,
             QStringLiteral("v4"));
    QVERIFY(store.get(QStringLiteral("doc.tex"), ids.first()).id.isEmpty());  // 最旧已被裁剪

    QVERIFY(store.remove(QStringLiteral("doc.tex"), list.last().id));
    QCOMPARE(store.list(QStringLiteral("doc.tex")).size(), 2);
}

void TestV3::localSyncPushPull() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    sync::LocalSyncProvider remote(dir.path());
    QVERIFY(remote.ping());

    const sync::SyncResult r1 = remote.put(QStringLiteral("main.tex"),
                                            QStringLiteral("hello").toUtf8());
    QVERIFY(r1.ok);
    QVERIFY(remote.has(QStringLiteral("main.tex")));

    const sync::SyncResult r2 = remote.put(QStringLiteral("main.tex"),
                                            QStringLiteral("hello world").toUtf8(), 1);
    QVERIFY(r2.ok);  // 修订号匹配

    const sync::RemoteFile f = remote.fetch(QStringLiteral("main.tex"));
    QCOMPARE(QString::fromUtf8(f.content), QStringLiteral("hello world"));
    QCOMPARE(f.revision, 2);

    const auto all = remote.list();
    QCOMPARE(all.size(), 1);
    QVERIFY(remote.remove(QStringLiteral("main.tex")));
    QVERIFY(!remote.has(QStringLiteral("main.tex")));
}

void TestV3::syncConflictDetection() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    sync::LocalSyncProvider remote(dir.path());
    remote.put(QStringLiteral("main.tex"), QStringLiteral("v1").toUtf8());  // r1

    sync::SyncManager manager;
    manager.setProvider(&remote);

    // 本地基于 r1，但远端已是 r2 → 冲突
    remote.put(QStringLiteral("main.tex"), QStringLiteral("v2").toUtf8(), 1);
    const sync::SyncResult result = manager.syncDocument(
        QStringLiteral("main.tex"), QStringLiteral("my edit").toUtf8(), 1);
    QVERIFY(!result.ok);
    QCOMPARE(manager.state(), sync::SyncState::Conflict);
    QCOMPARE(manager.pendingCount(), 1);

    // 清空队列后基于 r2 重新推送成功
    manager.clearQueue();
    const sync::SyncResult ok = manager.syncDocument(
        QStringLiteral("main.tex"), QStringLiteral("my edit").toUtf8(), 2);
    QVERIFY(ok.ok);
    QCOMPARE(manager.state(), sync::SyncState::UpToDate);
}

void TestV3::syncOfflineQueue() {
    sync::SyncManager manager;  // 无 provider = 离线
    manager.enqueue(QStringLiteral("a.tex"), QStringLiteral("data").toUtf8());
    QCOMPARE(manager.pendingCount(), 1);
    QCOMPARE(manager.flush(), 0);
    QCOMPARE(manager.state(), sync::SyncState::Idle);
    QCOMPARE(manager.pendingCount(), 1);  // 保留

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    sync::LocalSyncProvider remote(dir.path());
    manager.setProvider(&remote);
    QCOMPARE(manager.flush(), 1);
    QCOMPARE(manager.pendingCount(), 0);
    QCOMPARE(manager.state(), sync::SyncState::UpToDate);
    QCOMPARE(QString::fromUtf8(remote.fetch(QStringLiteral("a.tex")).content),
             QStringLiteral("data"));
}

void TestV3::collaborationInterface() {
    sync::NullCollaborationProvider collab;
    QCOMPARE(collab.name(), QStringLiteral("单机（未启用协作）"));
    sync::Presence p;
    p.userId = QStringLiteral("u1");
    p.cursorPos = 42;
    collab.publishPresence(p);  // 空实现不应崩溃
    QVERIFY(collab.listPresence().isEmpty());
    QVERIFY(collab.fetchEdits(0).isEmpty());
}

void TestV3::configSyncPersists() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings settings(dir.filePath(QStringLiteral("cfg.ini")), QSettings::IniFormat);
    AppConfig config = AppConfig::loadFrom(settings);
    config.syncRootDir = QStringLiteral("D:/cloud/thesis");
    config.autoSaveIntervalSec = 120;
    config.saveTo(settings);

    AppConfig loaded = AppConfig::loadFrom(settings);
    QCOMPARE(loaded.syncRootDir, QStringLiteral("D:/cloud/thesis"));
    QCOMPARE(loaded.autoSaveIntervalSec, 120);
}

QTEST_MAIN(TestV3)
#include "test_v3.moc"
