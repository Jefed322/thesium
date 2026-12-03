#include "BibEntry.h"
#include "BibParser.h"
#include "CitationKeyGenerator.h"
#include "CitationService.h"
#include "LocalLibrary.h"
#include "SeedLibrary.h"
#include "ZoteroConnector.h"
#include "online/OnlineAdapters.h"

#include <QtTest>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>

using namespace PaperStudio::Bib;

class BibTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testParser();
    void testCitationKey();
    void testLibraryDedup();
    void testSeedLibrary();
    void testCitationService();
    void testCitationPreambleGuard();
    void testZoteroBbt();
    void testZoteroSqliteReadOnly();
    void testCnkiFallback();
    void testOnlineLive();
};

static const char* kSample = R"(@string{jmlr = "Journal of Machine Learning Research"}
@comment{a comment}
@article{zhang2023,
  author = {张三 and 李四 and Wang, Wei},
  title = {{Deep Learning} for Chinese {NLP}},
  journal = jmlr # {, Special Issue},
  year = {2023},
  doi = {10.1234/jmlr.2023.001},
  abstract = {第一行
    第二行含 {LaTeX}},
  keywords = {深度学习, 中文}
}
@article{Smith2020NatureABC,
  author = {Smith, John A. and Doe, Jane},
  title = {A Seminal Paper on Graphs},
  journal = {Nature},
  year = {2020},
  doi = {10.1038/s41586-020-0001-9},
  citationkey = {Smith2020NatureABC}
}
@inproceedings{li2024,
  author = {王五 and Zhexin, Li},
  title = {Conference Paper on Citation Keys},
  booktitle = "Proceedings of ACL",
  year = "2024"
}
)";

void BibTest::testParser() {
    ParseResult r = parseBib(QString::fromUtf8(kSample));
    QCOMPARE(r.entries.size(), 3);
    QVERIFY(r.issues.isEmpty());
    const BibEntry* zhang = nullptr;
    for (const BibEntry& e : r.entries) if (e.key == QStringLiteral("zhang2023")) zhang = &e;
    QVERIFY(zhang != nullptr);
    QCOMPARE(zhang->get(QStringLiteral("journal")),
             QStringLiteral("Journal of Machine Learning Research, Special Issue"));
    QVERIFY(zhang->get(QStringLiteral("abstract")).contains(QStringLiteral("{LaTeX}")));
    QVERIFY(zhang->get(QStringLiteral("abstract")).contains(QChar('\n')));
    QCOMPARE(zhang->authors().size(), 3);
}

void BibTest::testCitationKey() {
    ParseResult r = parseBib(QString::fromUtf8(kSample));
    CitationKeyGenerator gen;
    QCOMPARE(gen.render(r.entries.at(0)), QStringLiteral("zhang2023"));
    QVERIFY(CitationKeyGenerator::isBbtStableKey(QStringLiteral("Smith2020NatureABC")));
    QCOMPARE(CitationKeyGenerator::makeUnique(QStringLiteral("a2020"), {QStringLiteral("a2020")}),
             QStringLiteral("a2020a"));
    const auto mapping = gen.regenerate(r.entries);
    QCOMPARE(mapping.value(QStringLiteral("Smith2020NatureABC")), QStringLiteral("Smith2020NatureABC"));
    QCOMPARE(gen.chineseSurnamePinyin(QStringLiteral("欧阳")), QStringLiteral("ouyang"));
}

void BibTest::testLibraryDedup() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/library.bib");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(kSample);
    f.close();
    LocalLibrary lib(path);
    QCOMPARE(lib.load().entries.size(), 3);

    BibEntry dup;
    dup.type = QStringLiteral("article");
    dup.key = QStringLiteral("duplicate2024");
    dup.fields.insert(QStringLiteral("title"), QStringLiteral("Deep Learning for Chinese NLP"));
    dup.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San"));
    dup.fields.insert(QStringLiteral("year"), QStringLiteral("2024"));
    dup.fields.insert(QStringLiteral("doi"), QStringLiteral("https://DOI.org/10.1234/jmlr.2023.001"));
    dup.fields.insert(QStringLiteral("url"), QStringLiteral("https://example.org/paper"));
    dup.source = QStringLiteral("crossref");
    const AddOutcome outcome = lib.add(dup);
    QCOMPARE(outcome.action, QStringLiteral("merged"));
    QCOMPARE(outcome.entry.key, QStringLiteral("zhang2023"));
    QCOMPARE(outcome.entry.get(QStringLiteral("url")), QStringLiteral("https://example.org/paper"));
    QVERIFY(outcome.entry.extra.value(QStringLiteral("sources")).contains(QStringLiteral("crossref")));
    lib.save();
    QVERIFY(QFile::exists(lib.metaPath()));
    LocalLibrary reloaded(path);
    QCOMPARE(reloaded.load().entries.size(), 3);
    QVERIFY(!reloaded.search(QStringLiteral("citation")).isEmpty());
}

void BibTest::testSeedLibrary() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/library.bib");
    LocalLibrary lib(path);
    lib.load();

    auto ensure = [&lib]() {
        for (const BibEntry& e : SeedLibrary::entries()) {
            if (lib.get(e.key) == nullptr) lib.add(e, false);
        }
    };

    ensure();
    QVERIFY(lib.get(QStringLiteral("nature2020")) != nullptr);
    QVERIFY(lib.get(QStringLiteral("zhang2023")) != nullptr);
    const int seededCount = lib.all().size();

    // 同 key 用户条目优先：重复补齐不改变任何字段与数量。
    BibEntry* user = lib.get(QStringLiteral("nature2020"));
    user->fields.insert(QStringLiteral("title"), QStringLiteral("用户自定义标题"));
    ensure();
    QCOMPARE(lib.all().size(), seededCount);
    QCOMPARE(lib.get(QStringLiteral("nature2020"))->get(QStringLiteral("title")),
             QStringLiteral("用户自定义标题"));

    // 切换项目库后仍按 key 幂等补齐（模拟 applyLibraryScope）。
    const QString projectPath = dir.path() + QStringLiteral("/project/.paperstudio/library.bib");
    QDir().mkpath(QFileInfo(projectPath).absolutePath());
    lib.setPaths(projectPath);
    ensure();
    QVERIFY(lib.get(QStringLiteral("nature2020")) != nullptr);
    QVERIFY(lib.get(QStringLiteral("zhang2023")) != nullptr);
}

void BibTest::testCitationService() {
    const QString source = QStringLiteral(
        "\\chapter{引言}\n"
        "已有研究 \\cite{zhang2023}，后续 \\citep{li2024,Smith2020NatureABC}。\n"
        "断链 \\cite{missing2025}。\n");
    const QList<CiteOccurrence> occs = CitationService::scanCitations(source);
    QCOMPARE(occs.size(), 3);
    QCOMPARE(occs.at(1).keys.size(), 2);

    QTemporaryDir dir;
    QFile f(dir.path() + QStringLiteral("/l.bib"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(kSample);
    f.close();
    LocalLibrary lib(dir.path() + QStringLiteral("/l.bib"));
    lib.load();
    const HealthReport report = CitationService::checkHealth(source, lib);
    QCOMPARE(report.missing.keys(), QStringList{QStringLiteral("missing2025")});
    QCOMPARE(report.missing.value(QStringLiteral("missing2025")).first(), 3);
    QVERIFY(report.unreferenced.isEmpty());

    const auto inserted = CitationService::insertCitation(QStringLiteral("正文。"), 2,
                                                           {QStringLiteral("zhang2023")});
    QCOMPARE(inserted.first, QStringLiteral("正文\\cite{zhang2023}。"));
    const auto merged = CitationService::insertCitation(inserted.first, inserted.second,
                                                         {QStringLiteral("li2024")});
    QCOMPARE(merged.first, QStringLiteral("正文\\cite{zhang2023,li2024}。"));
    QCOMPARE(merged.first.at(merged.second), QChar('}'));
    QCOMPARE(CitationService::formatLabel({BibEntry(), BibEntry()}), QStringLiteral("[1,2]"));
}

void BibTest::testCitationPreambleGuard() {
    const QString source = QStringLiteral("\\documentclass{ctexart}\n"
                                           "% \\begin{document} 只是注释\n"
                                           "\\begin{document}\n"
                                           "% 正文前的注释行\n"
                                           "\n"
                                           "第一段正文。\n"
                                           "\\end{document}\n");
    const int bodyStart = source.indexOf(QStringLiteral("\\begin{document}"));
    QVERIFY(bodyStart > 0);

    // 光标在导言区：自动落到正文首行，不污染 \documentclass。
    bool moved = false;
    const auto atPreamble = CitationService::insertCitation(
        source, 0, {QStringLiteral("key2025")}, QStringLiteral("cite"), &moved);
    QVERIFY(moved);
    QVERIFY(atPreamble.first.startsWith(QStringLiteral("\\documentclass")));
    const int citePos = atPreamble.first.indexOf(QStringLiteral("\\cite{key2025}"));
    QVERIFY(citePos > bodyStart);
    QVERIFY(atPreamble.second > bodyStart);

    // 光标已在正文：不改动插入位置。
    bool movedInBody = true;
    const int bodyOffset = source.indexOf(QStringLiteral("第一段正文")) + 5;
    const auto inBody = CitationService::insertCitation(
        source, bodyOffset, {QStringLiteral("key2026")}, QStringLiteral("cite"), &movedInBody);
    QVERIFY(!movedInBody);
    QVERIFY(inBody.first.indexOf(QStringLiteral("\\cite{key2026}")) > bodyStart);

    // 无 document 环境的片段：保持原行为。
    bool movedNoEnv = true;
    const auto noEnv = CitationService::insertCitation(
        QStringLiteral("正文。"), 2, {QStringLiteral("k")}, QStringLiteral("cite"), &movedNoEnv);
    QVERIFY(!movedNoEnv);
    QCOMPARE(noEnv.first, QStringLiteral("正文\\cite{k}。"));

    // 只有被注释掉的 \begin{document}：不得误判为正文起点。
    bool movedCommentOnly = true;
    const QString commented = QStringLiteral("% \\begin{document}\n正文。\n");
    const auto commentOnly = CitationService::insertCitation(
        commented, 0, {QStringLiteral("k")}, QStringLiteral("cite"), &movedCommentOnly);
    QVERIFY(!movedCommentOnly);
    QCOMPARE(commentOnly.first, QStringLiteral("\\cite{k}% \\begin{document}\n正文。\n"));

    // 导言区已有的错误 cite 不应被合并，而应整体移到正文。
    const QString badPreamble = QStringLiteral("\\cite{old}\n\\begin{document}\n正文。\n");
    bool movedBad = false;
    const auto bad = CitationService::insertCitation(
        badPreamble, 1, {QStringLiteral("new")}, QStringLiteral("cite"), &movedBad);
    QVERIFY(movedBad);
    QVERIFY(!bad.first.contains(QStringLiteral("\\cite{old,new}")));
}

void BibTest::testZoteroBbt() {
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/bbt.bib");
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("@article{Smith2020NatureABC,\n  title={Graph},\n  year={2020},\n"
            "  citationkey={Smith2020NatureABC}\n}\n");
    f.close();
    QString err;
    const QList<BibEntry> entries = importBbtBib(path, &err);
    QCOMPARE(entries.size(), 1);
    QVERIFY(err.isEmpty());
    QCOMPARE(entries.first().source, QStringLiteral("zotero"));
    QCOMPARE(entries.first().extra.value(QStringLiteral("bbtKey")), QStringLiteral("Smith2020NatureABC"));
}

void BibTest::testZoteroSqliteReadOnly() {
    QTemporaryDir dir;
    const QString dbPath = dir.path() + QStringLiteral("/zotero.sqlite");
    const QString conn = QStringLiteral("mock-create");
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), conn);
    db.setDatabaseName(dbPath);
    QVERIFY(db.open());
    QSqlQuery q(db);
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE fields (fieldID INTEGER PRIMARY KEY, fieldName TEXT)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE itemTypes (itemTypeID INTEGER PRIMARY KEY, typeName TEXT)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE itemDataValues (valueID INTEGER PRIMARY KEY, value TEXT)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE items (itemID INTEGER PRIMARY KEY, key TEXT, itemTypeID INTEGER, libraryID INTEGER)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE deletedItems (itemID INTEGER)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE itemData (itemID INTEGER, fieldID INTEGER, valueID INTEGER)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE creators (creatorID INTEGER PRIMARY KEY, firstName TEXT, lastName TEXT)")));
    QVERIFY(q.exec(QStringLiteral("CREATE TABLE itemCreators (itemID INTEGER, creatorID INTEGER, creatorTypeID INTEGER, orderIndex INTEGER)")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO fields VALUES (1,'title'),(2,'date'),(3,'DOI')")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO itemTypes VALUES (1,'journalArticle')")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO items VALUES (1,'ZOTKEY123',1,1)")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO items VALUES (2,'DELETED',1,1)")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO deletedItems VALUES (2)")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO itemDataValues VALUES (1,'中文测试'),(2,'2022-05-01'),(3,'10.5555/zot.2022')")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO itemData VALUES (1,1,1),(1,2,2),(1,3,3)")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO creators VALUES (1,'','赵六')")));
    QVERIFY(q.exec(QStringLiteral("INSERT INTO itemCreators VALUES (1,1,8,0)")));
    db.close();
    QSqlDatabase::removeDatabase(conn);

    QString err;
    const QList<BibEntry> entries = importZoteroSqlite(dbPath, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(entries.size(), 1);
    QCOMPARE(entries.first().key, QStringLiteral("zoteroZOTKEY123"));
    QVERIFY(entries.first().get(QStringLiteral("author")).contains(QStringLiteral("赵六")));
    QCOMPARE(entries.first().year(), QStringLiteral("2022"));
    QCOMPARE(entries.first().doi(), QStringLiteral("10.5555/zot.2022"));
}

void BibTest::testCnkiFallback() {
    CnkiManualAdapter adapter;
    bool threw = false;
    try {
        adapter.search(QStringLiteral("中文"));
    } catch (const QString& msg) {
        threw = msg.contains(QStringLiteral("手动导入"));
    }
    QVERIFY(threw);
}

void BibTest::testOnlineLive() {
    // 默认跳过；设置 PAPERSTUDIO_LIVE=1 时实测 Crossref 网络链路。
    if (qEnvironmentVariableIsEmpty("PAPERSTUDIO_LIVE")) {
        QSKIP("设置 PAPERSTUDIO_LIVE=1 可启用真实 API 验证");
    }
    CrossrefAdapter adapter;
    try {
        const QList<NormalizedRecord> records = adapter.search(QStringLiteral("citation management"), 1, 2);
        QVERIFY(!records.isEmpty());
        QVERIFY(!records.first().title.isEmpty());
        QVERIFY(!records.first().sourceId.isEmpty() || !records.first().doi.isEmpty());
    } catch (const QString& err) {
        QSKIP(qPrintable(QStringLiteral("网络不可达：") + err));
    }
}

QTEST_MAIN(BibTest)
#include "test_bib.moc"
