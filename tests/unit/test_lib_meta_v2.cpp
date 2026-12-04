#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

#include "BibEntry.h"
#include "LocalLibrary.h"
#include "LibraryGroups.h"
#include "DuplicateFinder.h"

using namespace PaperStudio::Bib;

class TestLibMetaV2 : public QObject {
    Q_OBJECT
private slots:
    void v1MetaBackwardCompatible();
    void v2MetaRoundTrip();
    void groupTwoLevelConstraint();
    void trashRestorePurge();
    void renameKeyAndBatchUpdate();
    void duplicateDetection();
};

BibEntry makeEntry(const QString& key, const QString& title, const QString& year,
                   const QString& doi = {}) {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = key;
    e.fields.insert(QStringLiteral("title"), title);
    e.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San"));
    e.fields.insert(QStringLiteral("year"), year);
    if (!doi.isEmpty()) e.fields.insert(QStringLiteral("doi"), doi);
    return e;
}

void TestLibMetaV2::v1MetaBackwardCompatible() {
    QTemporaryDir dir;
    const QString bib = dir.filePath(QStringLiteral("refs.bib"));
    const QString meta = dir.filePath(QStringLiteral("refs.paper-meta.json"));

    QFile b(bib);
    QVERIFY(b.open(QIODevice::WriteOnly));
    b.write(makeEntry("a2020", "Old Paper", "2020").toBib().toUtf8());
    b.close();

    // 手写 v1 旁车 JSON（无新字段）
    QJsonObject e1;
    e1.insert(QStringLiteral("uid"), QStringLiteral("u1"));
    e1.insert(QStringLiteral("pdfPath"), QStringLiteral("D:/papers/a.pdf"));
    QJsonArray tags;
    tags.append(QStringLiteral("tag1"));
    e1.insert(QStringLiteral("tags"), tags);
    QJsonObject entries;
    entries.insert(QStringLiteral("a2020"), e1);
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("entries"), entries);
    QFile m(meta);
    QVERIFY(m.open(QIODevice::WriteOnly));
    m.write(QJsonDocument(root).toJson());
    m.close();

    LocalLibrary lib(bib, meta);
    const LibraryState state = lib.load();
    QCOMPARE(state.entries.size(), 1);
    const BibEntry* e = lib.get("a2020");
    QVERIFY(e != nullptr);
    QCOMPARE(e->uid, QStringLiteral("u1"));
    QCOMPARE(e->pdfPath, QStringLiteral("D:/papers/a.pdf"));
    QCOMPARE(e->attachments.size(), 1);  // 由 pdfPath 自动镜像
    QCOMPARE(e->rating, 0);
    QVERIFY(!e->read);
    QVERIFY(!e->trashed);
    QVERIFY(e->groupId.isEmpty());
}

void TestLibMetaV2::v2MetaRoundTrip() {
    QTemporaryDir dir;
    const QString bib = dir.filePath(QStringLiteral("refs.bib"));
    LocalLibrary lib(bib);
    BibEntry e = makeEntry("b2021", "New Paper", "2021");
    e.rating = 4;
    e.read = true;
    e.notes = QStringLiteral("核心结论：方法有效");
    e.attachments << QStringLiteral("D:/papers/b.pdf");
    e.pdfPath = QStringLiteral("D:/papers/b.pdf");
    lib.add(e);
    QVERIFY(lib.setGroup("b2021", "g1"));
    lib.save();

    LocalLibrary reloaded(bib);
    reloaded.load();
    const BibEntry* r = reloaded.get("b2021");
    QVERIFY(r != nullptr);
    QCOMPARE(r->rating, 4);
    QVERIFY(r->read);
    QCOMPARE(r->groupId, QStringLiteral("g1"));
    QCOMPARE(r->notes, QStringLiteral("核心结论：方法有效"));
    QCOMPARE(r->attachments.size(), 1);

    // 旁车 JSON 版本应为 2
    QFile mf(reloaded.metaPath());
    QVERIFY(mf.open(QIODevice::ReadOnly));
    const QJsonObject root = QJsonDocument::fromJson(mf.readAll()).object();
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 2);
}

void TestLibMetaV2::groupTwoLevelConstraint() {
    LibraryGroups g;
    GroupNode top;
    top.id = "g1";
    top.name = QStringLiteral("机器学习");
    QVERIFY(g.add(top));

    GroupNode sub;
    sub.id = "g1a";
    sub.name = QStringLiteral("深度学习");
    sub.parentId = "g1";
    QVERIFY(g.add(sub));
    QCOMPARE(g.depth("g1"), 1);
    QCOMPARE(g.depth("g1a"), 2);

    GroupNode third;
    third.id = "g1a1";
    third.name = QStringLiteral("三级");
    third.parentId = "g1a";
    QString err;
    QVERIFY(!g.add(third, &err));
    QVERIFY(err.contains(QStringLiteral("两级")));

    QCOMPARE(g.children("g1").size(), 1);
    QVERIFY(g.remove("g1"));
    QCOMPARE(g.depth("g1a"), 1);  // 子节点提升为顶级
}

void TestLibMetaV2::trashRestorePurge() {
    QTemporaryDir dir;
    LocalLibrary lib(dir.filePath(QStringLiteral("refs.bib")));
    lib.add(makeEntry("t1", "Paper T1", "2020"));
    lib.add(makeEntry("t2", "Paper T2", "2021"));
    QCOMPARE(lib.all().size(), 2);

    QVERIFY(lib.remove("t1"));
    QCOMPARE(lib.all().size(), 1);
    QCOMPARE(lib.trashedEntries().size(), 1);
    QVERIFY(lib.get("t1")->trashed);

    QVERIFY(lib.restore("t1"));
    QCOMPARE(lib.all().size(), 2);

    QVERIFY(lib.purge("t2"));
    QVERIFY(lib.get("t2") == nullptr);
    QCOMPARE(lib.all().size(), 1);
}

void TestLibMetaV2::renameKeyAndBatchUpdate() {
    QTemporaryDir dir;
    LocalLibrary lib(dir.filePath(QStringLiteral("refs.bib")));
    lib.add(makeEntry("old2020", "Old Key Paper", "2020"));

    QString err;
    QVERIFY(lib.renameKey("old2020", "new2020", &err));
    QVERIFY(lib.get("old2020") == nullptr);
    QVERIFY(lib.get("new2020") != nullptr);
    QCOMPARE(lib.get("new2020")->fields.value(QStringLiteral("key")), QStringLiteral("new2020"));

    QList<QPair<QString, BibEntry>> updates;
    BibEntry u = *lib.get("new2020");
    u.rating = 5;
    updates.append({QStringLiteral("new2020"), u});
    QCOMPARE(lib.batchUpdate(updates), 1);
    QCOMPARE(lib.get("new2020")->rating, 5);

    QString err2;
    QVERIFY(!lib.renameKey("missing", "x", &err2));
}

void TestLibMetaV2::duplicateDetection() {
    QList<BibEntry> entries;
    entries << makeEntry("a", "Deep Learning Review", "2020", "10.1000/a");
    entries << makeEntry("b", "Deep Learning Review", "2020", "10.1000/a");
    entries << makeEntry("c", "Completely Different Topic", "2019");

    const QList<DuplicatePair> pairs = findDuplicates(entries);
    QCOMPARE(pairs.size(), 1);
    QCOMPARE(pairs.first().reason, QStringLiteral("fingerprint"));
    QCOMPARE(pairs.first().keyA, QStringLiteral("a"));
    QCOMPARE(pairs.first().keyB, QStringLiteral("b"));
}

QTEST_MAIN(TestLibMetaV2)
#include "test_lib_meta_v2.moc"
