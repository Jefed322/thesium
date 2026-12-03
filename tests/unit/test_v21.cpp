#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTextStream>

#include "AppSettings.h"
#include "LibraryManager.h"
#include "LocalLibrary.h"
#include "SessionStore.h"
#include "SettingsDialog.h"

using namespace paper;

class TestV21 : public QObject {
    Q_OBJECT

private slots:
    void snapshotRoundtripAndCleanup();
    void snapshotNewerThanFile();
    void sessionStateAndRecents();
    void libraryScopeSwitch();
    void libraryPathsAreIsolated();
    void configPersistsNewOptions();
    void settingsDialogExposesNewOptions();
};

void TestV21::snapshotRoundtripAndCleanup() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    const QString doc = QDir(dir.path()).absoluteFilePath(QStringLiteral("doc.tex"));

    DocumentSnapshot snap;
    snap.filePath = doc;
    snap.source = QStringLiteral("\\section{一}\n正文");
    snap.timestampMs = QDateTime::currentMSecsSinceEpoch();
    snap.cursorPos = 7;
    snap.mode = QStringLiteral("visual");
    snap.dirty = true;
    QVERIFY(store.saveSnapshot(snap));
    QVERIFY(store.hasSnapshot(doc));

    const DocumentSnapshot loaded = store.loadSnapshot(doc);
    QCOMPARE(loaded.filePath, snap.filePath);
    QCOMPARE(loaded.source, snap.source);
    QCOMPARE(loaded.cursorPos, snap.cursorPos);
    QCOMPARE(loaded.mode, snap.mode);
    QVERIFY(loaded.dirty);
    QCOMPARE(loaded.timestampMs, snap.timestampMs);

    QVERIFY(store.clearSnapshot(doc));
    QVERIFY(!store.hasSnapshot(doc));
    QVERIFY(store.loadSnapshot(doc).source.isEmpty());
}

void TestV21::snapshotNewerThanFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString doc = QDir(dir.path()).absoluteFilePath(QStringLiteral("saved.tex"));
    QFile f(doc);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("saved");
    f.close();

    SessionStore store(dir.path());
    DocumentSnapshot snap;
    snap.filePath = doc;
    snap.dirty = true;
    snap.timestampMs = QFileInfo(doc).lastModified().toMSecsSinceEpoch();
    QVERIFY(!store.snapshotIsNewerThanFile(snap));
    snap.timestampMs += 60000;
    QVERIFY(store.snapshotIsNewerThanFile(snap));
    snap.dirty = false;
    QVERIFY(!store.snapshotIsNewerThanFile(snap));

    snap.filePath.clear();
    snap.dirty = true;
    QVERIFY(store.snapshotIsNewerThanFile(snap));  // 未命名文档始终可恢复
}

void TestV21::sessionStateAndRecents() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    const QString a = QDir(dir.path()).absoluteFilePath(QStringLiteral("a.tex"));
    const QString b = QDir(dir.path()).absoluteFilePath(QStringLiteral("b.tex"));
    for (const QString& path : {a, b}) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("x");
        f.close();
    }

    SessionState state;
    state.lastFile = a;
    state.cursorPos = 42;
    state.mode = QStringLiteral("source");
    state.recents = {a, b};
    QVERIFY(store.saveState(state));
    const SessionState loaded = store.loadState();
    QCOMPARE(loaded.lastFile, a);
    QCOMPARE(loaded.cursorPos, 42);
    QCOMPARE(loaded.recents.size(), 2);

    store.addRecent(b, 2);
    const SessionState after = store.loadState();
    QCOMPARE(after.recents.first(), b);
    QCOMPARE(after.recents.size(), 2);

    store.addRecent(QDir(dir.path()).absoluteFilePath(QStringLiteral("deleted.tex")));
    QVERIFY(!store.loadState().recents.contains(QStringLiteral("deleted.tex")));
}

void TestV21::libraryScopeSwitch() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString globalBib = QDir(dir.path()).absoluteFilePath(QStringLiteral("global.bib"));
    const QString globalCache = QDir(dir.path()).absoluteFilePath(QStringLiteral("global-cache.json"));
    const QString projectDir = QDir(dir.path()).absoluteFilePath(QStringLiteral("paperA"));
    QVERIFY(QDir().mkpath(projectDir));

    using PaperStudio::Bib::LibraryManager;
    LibraryManager mgr(globalBib, globalCache);
    QCOMPARE(mgr.mode(), LibraryManager::Mode::Project);

    // 无项目文件时回退全局库。
    QCOMPARE(mgr.activeScope().bibPath, globalBib);
    QCOMPARE(mgr.activeScope().cachePath, globalCache);
    QCOMPARE(mgr.activeScope().label, QStringLiteral("全局库"));

    mgr.setProjectFile(QDir(projectDir).absoluteFilePath(QStringLiteral("main.tex")));
    const PaperStudio::Bib::LibraryScope project = mgr.activeScope();
    QCOMPARE(project.bibPath, LibraryManager::projectBibPath(projectDir));
    QCOMPARE(project.cachePath, LibraryManager::projectCachePath(projectDir));
    QVERIFY(project.bibPath.contains(QStringLiteral(".paperstudio")));
    QVERIFY(project.label.contains(QStringLiteral("paperA")));
    QVERIFY(project.metaPath.startsWith(projectDir));

    mgr.setMode(LibraryManager::Mode::Global);
    QCOMPARE(mgr.activeScope().bibPath, globalBib);
    QCOMPARE(mgr.activeScope().cachePath, globalCache);
}

void TestV21::libraryPathsAreIsolated() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dirA = QDir(dir.path()).absoluteFilePath(QStringLiteral("A"));
    const QString dirB = QDir(dir.path()).absoluteFilePath(QStringLiteral("B"));
    QVERIFY(QDir().mkpath(dirA));
    QVERIFY(QDir().mkpath(dirB));
    const QString bibA = QDir(dirA).absoluteFilePath(QStringLiteral("library.bib"));
    const QString bibB = QDir(dirB).absoluteFilePath(QStringLiteral("library.bib"));

    auto writeBibFile = [](const QString& path, const QString& key) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return false;
        QTextStream out(&f);
        out << QStringLiteral("@article{%1, title={Title %1}, author={Someone}, year={2024}}\n")
                   .arg(key);
        return true;
    };
    QVERIFY(writeBibFile(bibA, QStringLiteral("alpha")));
    QVERIFY(writeBibFile(bibB, QStringLiteral("beta")));

    PaperStudio::Bib::LocalLibrary lib(bibA);
    QCOMPARE(lib.load().entries.size(), 1);
    QVERIFY(lib.get(QStringLiteral("alpha")) != nullptr);
    QVERIFY(lib.get(QStringLiteral("beta")) == nullptr);

    lib.setPaths(bibB);
    QVERIFY(lib.get(QStringLiteral("alpha")) == nullptr);
    QVERIFY(lib.get(QStringLiteral("beta")) != nullptr);
    QVERIFY(lib.bibPath() == bibB);
}

void TestV21::configPersistsNewOptions() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings settings(QDir(dir.path()).absoluteFilePath(QStringLiteral("settings.ini")),
                       QSettings::IniFormat);
    AppConfig config = AppConfig::defaults();
    config.autoSaveEnabled = false;
    config.autoSaveIntervalSec = 120;
    config.libraryScope = LibraryScopeMode::Global;
    config.saveTo(settings);

    const AppConfig loaded = AppConfig::loadFrom(settings);
    QVERIFY(!loaded.autoSaveEnabled);
    QCOMPARE(loaded.autoSaveIntervalSec, 120);
    QCOMPARE(loaded.libraryScope, LibraryScopeMode::Global);
}

void TestV21::settingsDialogExposesNewOptions() {
    SettingsDialog dialog(AppConfig::defaults());
    QComboBox* scope = dialog.findChild<QComboBox*>(QStringLiteral("libraryScopeCombo"));
    QVERIFY(scope);
    QVERIFY(scope->findData(static_cast<int>(LibraryScopeMode::Global)) >= 0);
    scope->setCurrentIndex(scope->findData(static_cast<int>(LibraryScopeMode::Global)));

    const QList<QCheckBox*> boxes = dialog.findChildren<QCheckBox*>();
    bool foundAutoSave = false;
    for (QCheckBox* box : boxes) {
        if (box->text().contains(QStringLiteral("自动保存"))) {
            box->setChecked(false);
            foundAutoSave = true;
        }
    }
    QVERIFY(foundAutoSave);

    const QList<QSpinBox*> spins = dialog.findChildren<QSpinBox*>();
    bool foundInterval = false;
    for (QSpinBox* spin : spins) {
        if (spin->suffix().contains(QStringLiteral("秒")) && spin->maximum() == 3600) {
            spin->setValue(90);
            foundInterval = true;
        }
    }
    QVERIFY(foundInterval);

    const AppConfig config = dialog.config();
    QCOMPARE(config.libraryScope, LibraryScopeMode::Global);
    QVERIFY(!config.autoSaveEnabled);
    QCOMPARE(config.autoSaveIntervalSec, 90);
}

QTEST_MAIN(TestV21)
#include "test_v21.moc"
