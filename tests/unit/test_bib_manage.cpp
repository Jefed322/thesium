#include "BibEntry.h"
#include "BibParser.h"
#include "BibSync.h"
#include "BibValidator.h"
#include "CitationService.h"
#include "LibraryQuery.h"
#include "LocalLibrary.h"
#include "SmartGroup.h"

#include <QtTest>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

using namespace PaperStudio::Bib;

namespace {

BibEntry makeEntry(const QString& key, const QString& title, const QString& year,
                   const QString& author = QStringLiteral("Smith, John")) {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = key;
    e.fields.insert(QStringLiteral("key"), key);
    e.fields.insert(QStringLiteral("title"), title);
    e.fields.insert(QStringLiteral("year"), year);
    e.fields.insert(QStringLiteral("author"), author);
    e.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of Testing"));
    return e;
}

void writeText(const QString& path, const QString& text) {
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(f.errorString()));
    f.write(text.toUtf8());
    f.close();
}

QString readText(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QString t = QString::fromUtf8(f.readAll());
    f.close();
    return t;
}

const char* kBib = R"(@article{a2020,
  author = {Smith, John},
  title = {Alpha Paper},
  journal = {Nature},
  year = {2020},
  doi = {10.1038/s41586-020-0001-9}
}
@article{b2021,
  author = {Zhang, San},
  title = {Beta Paper},
  journal = {Science},
  year = {2021}
}
)";

} // namespace

class BibManageTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    // LibraryQuery
    void queryFieldPrefixSyntax();
    void queryMultiPhraseModes();
    void queryFilters();
    void querySorting();

    // SmartGroup
    void smartRuleOperators();
    void smartGroupJoin();
    void smartGroupPersistence();
    void smartGroupRejectsInvalid();

    // BibSync
    void stampAndDetect();
    void mergeExternalAddAndUpdate();
    void mergeConflictBothModified();
    void mergeKeyCollision();

    // BibValidator
    void validateEntryBasics();
    void validateCitationKey();

    // LocalLibrary
    void loadReportsMissingFile();
    void saveCheckedWritesBackup();
    void addKeyConflictPolicies();
    void mergeExternalOnLibrary();
    void tagsRoundTrip();
    void searchExcludesTrashed();

    // CitationService
    void updateCitationAddRemove();
    void updateCitationRemovesEmptyCommand();
    void removeAndRenameKeyInCitations();
    void collectCitedOrder();
    void bibliographyPreviewReportsMissing();
};

void BibManageTest::queryFieldPrefixSyntax() {
    QList<BibEntry> entries {
        makeEntry(QStringLiteral("a2020"), QStringLiteral("Alpha Paper"), QStringLiteral("2020")),
        makeEntry(QStringLiteral("b2021"), QStringLiteral("Beta Paper"), QStringLiteral("2021"),
                  QStringLiteral("Zhang, San")),
    };

    LibraryQuery q = LibraryQuery::fromText(QStringLiteral("author:zhang"));
    QCOMPARE(q.field, QueryField::Author);
    const QList<BibEntry> hit = runQuery(entries, q);
    QCOMPARE(hit.size(), 1);
    QCOMPARE(hit.first().key, QStringLiteral("b2021"));

    LibraryQuery plain = LibraryQuery::fromText(QStringLiteral("alpha"));
    QCOMPARE(plain.field, QueryField::Any);
    QCOMPARE(runQuery(entries, plain).size(), 1);

    // 无法识别的前缀按普通关键词处理，不应吞掉冒号后的内容。
    LibraryQuery unknown = LibraryQuery::fromText(QStringLiteral("foo:bar"));
    QCOMPARE(unknown.field, QueryField::Any);
    QCOMPARE(unknown.phrases, QStringList{QStringLiteral("foo:bar")});
}

void BibManageTest::queryMultiPhraseModes() {
    QList<BibEntry> entries {
        makeEntry(QStringLiteral("a2020"), QStringLiteral("Alpha Beta"), QStringLiteral("2020")),
        makeEntry(QStringLiteral("b2021"), QStringLiteral("Alpha Gamma"), QStringLiteral("2021")),
    };

    LibraryQuery all = LibraryQuery::fromText(QStringLiteral("alpha beta"));
    QCOMPARE(all.mode, MatchMode::All);
    QCOMPARE(runQuery(entries, all).size(), 1);

    LibraryQuery any;
    any.phrases = {QStringLiteral("beta"), QStringLiteral("gamma")};
    any.mode = MatchMode::Any;
    QCOMPARE(runQuery(entries, any).size(), 2);

    // 引号短语作为一个整体，不可拆开匹配。
    LibraryQuery phrase = LibraryQuery::fromText(QStringLiteral("\"alpha beta\""));
    QCOMPARE(phrase.mode, MatchMode::Phrase);
    QCOMPARE(runQuery(entries, phrase).size(), 1);
}

void BibManageTest::queryFilters() {
    BibEntry a = makeEntry(QStringLiteral("a2020"), QStringLiteral("Alpha"), QStringLiteral("2020"));
    a.rating = 4;
    a.read = true;
    a.tags = {QStringLiteral("待精读")};
    a.groupId = QStringLiteral("g1");
    a.pdfPath = QStringLiteral("D:/papers/a.pdf");
    a.attachments = {a.pdfPath};

    BibEntry b = makeEntry(QStringLiteral("b2021"), QStringLiteral("Beta"), QStringLiteral("2021"));
    b.rating = 1;

    BibEntry trashed = makeEntry(QStringLiteral("c2019"), QStringLiteral("Gamma"),
                                 QStringLiteral("2019"));
    trashed.trashed = true;

    const QList<BibEntry> all {a, b, trashed};

    LibraryQuery q;
    q.minRating = 3;
    QCOMPARE(runQuery(all, q).size(), 1);

    q = LibraryQuery();
    q.read = ReadFilter::Unread;
    QCOMPARE(runQuery(all, q).size(), 1);
    QCOMPARE(runQuery(all, q).first().key, QStringLiteral("b2021"));

    q = LibraryQuery();
    q.tags = {QStringLiteral("待精读")};
    QCOMPARE(runQuery(all, q).size(), 1);

    q = LibraryQuery();
    q.groupId = QStringLiteral("g1");
    QCOMPARE(runQuery(all, q).size(), 1);

    q = LibraryQuery();
    q.requireAttachment = true;
    QCOMPARE(runQuery(all, q).size(), 1);

    q = LibraryQuery();
    q.yearFrom = 2021;
    QCOMPARE(runQuery(all, q).size(), 1);

    // 默认排除回收站；onlyTrashed 只看回收站。
    q = LibraryQuery();
    QCOMPARE(runQuery(all, q).size(), 2);
    q.onlyTrashed = true;
    QCOMPARE(runQuery(all, q).size(), 1);
    QCOMPARE(runQuery(all, q).first().key, QStringLiteral("c2019"));
}

void BibManageTest::querySorting() {
    QList<BibEntry> entries {
        makeEntry(QStringLiteral("b"), QStringLiteral("Beta"), QStringLiteral("2021")),
        makeEntry(QStringLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("2020")),
    };

    LibraryQuery q;
    q.sort = SortField::Year;
    q.order = Qt::DescendingOrder;
    const QList<BibEntry> desc = runQuery(entries, q);
    QCOMPARE(desc.first().key, QStringLiteral("b"));

    q.order = Qt::AscendingOrder;
    QCOMPARE(runQuery(entries, q).first().key, QStringLiteral("a"));

    q.sort = SortField::Title;
    QCOMPARE(runQuery(entries, q).first().key, QStringLiteral("a"));

    q.limit = 1;
    QCOMPARE(runQuery(entries, q).size(), 1);
}

void BibManageTest::smartRuleOperators() {
    const BibEntry e = makeEntry(QStringLiteral("a2020"), QStringLiteral("Deep Learning"),
                                  QStringLiteral("2020"));

    SmartRule r;
    r.field = QString::fromLatin1(SmartField::Title);
    r.op = QString::fromLatin1(SmartOp::Contains);
    r.value = QStringLiteral("deep");
    QVERIFY(r.isValid());
    QVERIFY(r.matches(e));

    r.op = QString::fromLatin1(SmartOp::NotContains);
    QVERIFY(!r.matches(e));

    r.op = QString::fromLatin1(SmartOp::Equals);
    r.value = QStringLiteral("Deep Learning");
    QVERIFY(r.matches(e));

    SmartRule yearRule;
    yearRule.field = QString::fromLatin1(SmartField::Year);
    yearRule.op = QString::fromLatin1(SmartOp::GreaterEqual);
    yearRule.value = QStringLiteral("2020");
    QVERIFY(yearRule.isValid());
    QVERIFY(yearRule.matches(e));

    yearRule.value = QStringLiteral("2021");
    QVERIFY(!yearRule.matches(e));

    // 年份缺失时数值比较不应误判为 0。
    BibEntry noYear = e;
    noYear.fields.remove(QStringLiteral("year"));
    yearRule.value = QStringLiteral("2000");
    QVERIFY(!yearRule.matches(noYear));

    SmartRule emptyRule;
    emptyRule.field = QString::fromLatin1(SmartField::Notes);
    emptyRule.op = QString::fromLatin1(SmartOp::IsEmpty);
    QVERIFY(emptyRule.isValid());
    QVERIFY(emptyRule.matches(e));
}

void BibManageTest::smartGroupJoin() {
    BibEntry e = makeEntry(QStringLiteral("a2020"), QStringLiteral("Deep Learning"),
                           QStringLiteral("2020"));

    SmartRule titleRule;
    titleRule.field = QString::fromLatin1(SmartField::Title);
    titleRule.op = QString::fromLatin1(SmartOp::Contains);
    titleRule.value = QStringLiteral("deep");

    SmartRule yearRule;
    yearRule.field = QString::fromLatin1(SmartField::Year);
    yearRule.op = QString::fromLatin1(SmartOp::Greater);
    yearRule.value = QStringLiteral("2021");

    SmartGroup all;
    all.id = QStringLiteral("s1");
    all.name = QStringLiteral("全部满足");
    all.join = SmartJoin::All;
    all.rules = {titleRule, yearRule};
    QVERIFY(all.isValid());
    QVERIFY(!all.matches(e));

    SmartGroup any = all;
    any.id = QStringLiteral("s2");
    any.join = SmartJoin::Any;
    QVERIFY(any.matches(e));
}

void BibManageTest::smartGroupPersistence() {
    SmartGroup g;
    g.id = QStringLiteral("recent");
    g.name = QStringLiteral("近五年");
    g.join = SmartJoin::All;
    SmartRule r;
    r.field = QString::fromLatin1(SmartField::Year);
    r.op = QString::fromLatin1(SmartOp::GreaterEqual);
    r.value = QStringLiteral("2021");
    g.rules = {r};

    SmartGroupSet set;
    QString error;
    QVERIFY2(set.add(g, &error), qPrintable(error));
    QVERIFY(set.contains(QStringLiteral("recent")));

    const QJsonArray arr = set.toJson();
    SmartGroupSet restored;
    restored.fromJson(arr);
    QCOMPARE(restored.groups().size(), 1);
    QCOMPARE(restored.find(QStringLiteral("recent")).name, QStringLiteral("近五年"));
    QCOMPARE(restored.find(QStringLiteral("recent")).rules.size(), 1);

    const QList<BibEntry> entries {
        makeEntry(QStringLiteral("a"), QStringLiteral("A"), QStringLiteral("2020")),
        makeEntry(QStringLiteral("b"), QStringLiteral("B"), QStringLiteral("2023")),
    };
    QCOMPARE(set.keysOf(QStringLiteral("recent"), entries), QStringList{QStringLiteral("b")});
}

void BibManageTest::smartGroupRejectsInvalid() {
    SmartGroup g;
    g.id = QStringLiteral("bad");
    QString error;
    // 没有规则
    QVERIFY(!g.isValid(&error));
    QVERIFY(!error.isEmpty());

    SmartRule r;
    r.field = QStringLiteral("nonexistent-field");
    r.op = QString::fromLatin1(SmartOp::Contains);
    r.value = QStringLiteral("x");
    g.rules = {r};
    QVERIFY(!g.isValid(&error));

    SmartGroupSet set;
    QVERIFY(!set.add(g, &error));
    QVERIFY(set.groups().isEmpty());

    // 落盘里的非法分组被跳过，而不是让整库加载失败。
    QJsonArray arr;
    arr.append(g.toJson());
    SmartGroupSet restored;
    restored.fromJson(arr);
    QVERIFY(restored.groups().isEmpty());
}

void BibManageTest::stampAndDetect() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("x.bib"));

    QVERIFY(!stampOf(path).valid());

    writeText(path, QString::fromUtf8(kBib));
    const FileStamp base = stampOf(path);
    QVERIFY(base.valid());
    QCOMPARE(detectExternalChange(path, base), ExternalChange::None);

    // 内容不变、仅 mtime 变化 → 仍判定为无变化（靠 sha256 兜底）。
    QTest::qSleep(1100);
    writeText(path, QString::fromUtf8(kBib));
    QCOMPARE(detectExternalChange(path, base), ExternalChange::None);

    writeText(path, QString::fromUtf8(kBib) + QStringLiteral("\n@misc{z2024,title={Z}}\n"));
    QCOMPARE(detectExternalChange(path, base), ExternalChange::Modified);

    QFile::remove(path);
    QCOMPARE(detectExternalChange(path, base), ExternalChange::Deleted);

    QCOMPARE(detectExternalChange(path, FileStamp()), ExternalChange::Unknown);
}

void BibManageTest::mergeExternalAddAndUpdate() {
    const BibEntry a = makeEntry(QStringLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("2020"));
    const BibEntry b = makeEntry(QStringLiteral("b"), QStringLiteral("Beta"), QStringLiteral("2021"));

    QMap<QString, BibEntry> base { {a.key, a}, {b.key, b} };

    // 磁盘：新增 c、改 b；本地：未改动。
    BibEntry bDisk = b;
    bDisk.fields.insert(QStringLiteral("title"), QStringLiteral("Beta Revised"));
    const BibEntry c = makeEntry(QStringLiteral("c"), QStringLiteral("Gamma"), QStringLiteral("2022"));

    MergeReport report;
    const QList<BibEntry> merged =
        mergeEntries(base, {a, bDisk, c}, {a, b}, &report);

    QCOMPARE(merged.size(), 3);
    QCOMPARE(report.added, 1);
    QCOMPARE(report.updated, 1);
    QVERIFY(report.clean());
    QVERIFY(report.summary().contains(QStringLiteral("新增")));

    // 磁盘删了 a、本地没动 → 跟随删除。
    MergeReport delReport;
    const QList<BibEntry> afterDelete = mergeEntries(base, {b}, {a, b}, &delReport);
    QCOMPARE(afterDelete.size(), 1);
    QCOMPARE(delReport.removed, 1);
    QVERIFY(delReport.clean());
}

void BibManageTest::mergeConflictBothModified() {
    const BibEntry a = makeEntry(QStringLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("2020"));
    QMap<QString, BibEntry> base { {a.key, a} };

    BibEntry diskA = a;
    diskA.fields.insert(QStringLiteral("title"), QStringLiteral("Alpha Disk"));
    BibEntry localA = a;
    localA.fields.insert(QStringLiteral("title"), QStringLiteral("Alpha Local"));

    MergeReport report;
    const QList<BibEntry> merged = mergeEntries(base, {diskA}, {localA}, &report);

    QCOMPARE(merged.size(), 1);
    QCOMPARE(report.conflicts.size(), 1);
    QCOMPARE(report.conflicts.first().kind, ConflictKind::BothModified);
    // 冲突时保留本地版本，不猜测。
    QCOMPARE(merged.first().get(QStringLiteral("title")), QStringLiteral("Alpha Local"));
    QVERIFY(!report.clean());
}

void BibManageTest::mergeKeyCollision() {
    QMap<QString, BibEntry> base;
    const BibEntry localNew = makeEntry(QStringLiteral("k"), QStringLiteral("Local Title"),
                                        QStringLiteral("2024"));
    const BibEntry diskNew = makeEntry(QStringLiteral("k"), QStringLiteral("Disk Title"),
                                       QStringLiteral("2023"));

    MergeReport report;
    const QList<BibEntry> merged = mergeEntries(base, {diskNew}, {localNew}, &report);

    QCOMPARE(merged.size(), 1);
    QCOMPARE(report.conflicts.size(), 1);
    QCOMPARE(report.conflicts.first().kind, ConflictKind::KeyCollision);
    QCOMPARE(merged.first().get(QStringLiteral("title")), QStringLiteral("Local Title"));
}

void BibManageTest::validateEntryBasics() {
    BibEntry e = makeEntry(QStringLiteral("a2020"), QStringLiteral("Alpha"), QStringLiteral("2020"));
    e.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1038/s41586-020-0001-9"));
    ValidationReport ok = validateEntry(e);
    QVERIFY(ok.ok());
    QVERIFY(!ok.hasErrors());

    BibEntry bad = e;
    bad.fields.remove(QStringLiteral("title"));
    bad.fields.insert(QStringLiteral("year"), QStringLiteral("20xx"));
    bad.fields.insert(QStringLiteral("doi"), QStringLiteral("not-a-doi"));
    ValidationReport report = validateEntry(bad);
    QVERIFY(report.hasErrors());
    QVERIFY(!report.summary().isEmpty());
    const QStringList msgs = report.messages(IssueLevel::Error);
    QVERIFY(!msgs.isEmpty());

    QVERIFY(isValidDoi(QStringLiteral("https://doi.org/10.1234/abc")));
    QVERIFY(!isValidDoi(QStringLiteral("10.12/abc")));

    // 类型缺失只是警告，不阻断保存。
    BibEntry noType = e;
    noType.type.clear();
    const ValidationReport warn = validateEntry(noType);
    QVERIFY(warn.ok());
    QVERIFY(warn.hasWarnings());
}

void BibManageTest::validateCitationKey() {
    QString error;
    QVERIFY(isValidCitationKey(QStringLiteral("zhang2023"), &error));
    QVERIFY(!isValidCitationKey(QString(), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!isValidCitationKey(QStringLiteral("has space"), &error));
    QVERIFY(!isValidCitationKey(QStringLiteral("a,b"), &error));
    QVERIFY(!isValidCitationKey(QStringLiteral("a{b}"), &error));
}

void BibManageTest::loadReportsMissingFile() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LocalLibrary lib(dir.filePath(QStringLiteral("absent.bib")));
    const LibraryState state = lib.load();
    QVERIFY(state.ok());
    QVERIFY(state.fileMissing);
    QVERIFY(state.entries.isEmpty());
}

void BibManageTest::saveCheckedWritesBackup() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    QCOMPARE(lib.load().entries.size(), 2);

    lib.add(makeEntry(QStringLiteral("c2022"), QStringLiteral("Gamma"), QStringLiteral("2022")));
    QString error;
    QVERIFY2(lib.saveChecked(&error), qPrintable(error));
    QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
    QVERIFY(lib.lastSaveError().isEmpty());

    LocalLibrary reloaded(path);
    QCOMPARE(reloaded.load().entries.size(), 3);
    // 保存后基线刷新，不应再报外部修改。
    QCOMPARE(reloaded.externalChange(), ExternalChange::None);
}

void BibManageTest::addKeyConflictPolicies() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    lib.load();

    const BibEntry clash = makeEntry(QStringLiteral("a2020"), QStringLiteral("Different Title"),
                                     QStringLiteral("2020"));

    // 默认策略：改名保留两条，不覆盖用户数据。
    const AddOutcome renamed = lib.add(clash, false);
    QCOMPARE(renamed.action, QStringLiteral("renamed"));
    QCOMPARE(renamed.entry.key, QStringLiteral("a2020-2"));
    QCOMPARE(lib.get(QStringLiteral("a2020"))->get(QStringLiteral("title")),
             QStringLiteral("Alpha Paper"));

    const AddOutcome rejected = lib.add(clash, false, KeyConflict::Reject);
    QCOMPARE(rejected.action, QStringLiteral("rejected"));
    QCOMPARE(lib.all().size(), 3);

    const AddOutcome overwritten = lib.add(clash, false, KeyConflict::Overwrite);
    QCOMPARE(overwritten.action, QStringLiteral("added"));
    QCOMPARE(lib.get(QStringLiteral("a2020"))->get(QStringLiteral("title")),
             QStringLiteral("Different Title"));

    // 空键不会写进库，而是拿到稳定占位键。
    BibEntry emptyKey = clash;
    emptyKey.key.clear();
    const AddOutcome unnamed = lib.add(emptyKey, false);
    QCOMPARE(unnamed.action, QStringLiteral("added"));
    QVERIFY(!unnamed.entry.key.isEmpty());
}

void BibManageTest::mergeExternalOnLibrary() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    lib.load();
    QCOMPARE(lib.all().size(), 2);
    QCOMPARE(lib.externalChange(), ExternalChange::None);

    // 外部编辑器追加一条。
    writeText(path, QString::fromUtf8(kBib)
               + QStringLiteral("\n@article{c2022,title={Gamma},year={2022},"
                                "author={Li, Si},journal={Cell}}\n"));
    QCOMPARE(lib.externalChange(), ExternalChange::Modified);

    // 本地也改了 b2021 → 外部只新增，无冲突。
    BibEntry localB = *lib.get(QStringLiteral("b2021"));
    localB.fields.insert(QStringLiteral("title"), QStringLiteral("Beta Local"));
    lib.update(QStringLiteral("b2021"), localB);

    QString error;
    const MergeReport report = lib.mergeExternal(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(report.clean());
    QCOMPARE(report.added, 1);
    QCOMPARE(lib.all().size(), 3);
    QCOMPARE(lib.get(QStringLiteral("b2021"))->get(QStringLiteral("title")),
             QStringLiteral("Beta Local"));

    // 合并后基线更新，磁盘未再变 → 不再报外部修改。
    QCOMPARE(lib.externalChange(), ExternalChange::None);

    // 本地与磁盘同时改同一条 → 冲突保留本地。
    BibEntry localA = *lib.get(QStringLiteral("a2020"));
    localA.fields.insert(QStringLiteral("title"), QStringLiteral("Alpha Local"));
    lib.update(QStringLiteral("a2020"), localA);

    QString disk = readText(path);
    disk.replace(QStringLiteral("Alpha Paper"), QStringLiteral("Alpha Disk"));
    writeText(path, disk);

    const MergeReport conflict = lib.mergeExternal();
    QCOMPARE(conflict.conflicts.size(), 1);
    QCOMPARE(conflict.conflicts.first().kind, ConflictKind::BothModified);
    QCOMPARE(lib.get(QStringLiteral("a2020"))->get(QStringLiteral("title")),
             QStringLiteral("Alpha Local"));
}

void BibManageTest::tagsRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));

    LocalLibrary lib(path);
    lib.load();
    lib.add(makeEntry(QStringLiteral("a2020"), QStringLiteral("Alpha"), QStringLiteral("2020")));

    QVERIFY(lib.addTag(QStringLiteral("a2020"), QStringLiteral("待精读")));
    QVERIFY(lib.addTag(QStringLiteral("a2020"), QStringLiteral("待精读")));  // 幂等
    QVERIFY(lib.addTag(QStringLiteral("a2020"), QStringLiteral("方法论")));
    QCOMPARE(lib.get(QStringLiteral("a2020"))->tags.size(), 2);

    QVERIFY(lib.removeTag(QStringLiteral("a2020"), QStringLiteral("待精读")));
    QCOMPARE(lib.get(QStringLiteral("a2020"))->tags.size(), 1);

    QVERIFY(lib.saveChecked());

    LocalLibrary reloaded(path);
    reloaded.load();
    QCOMPARE(reloaded.get(QStringLiteral("a2020"))->tags, QStringList{QStringLiteral("方法论")});
}

void BibManageTest::searchExcludesTrashed() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    lib.load();
    QVERIFY(lib.remove(QStringLiteral("b2021"), true));

    const QList<BibEntry> hits = lib.search(QStringLiteral("beta"));
    QVERIFY(hits.isEmpty());

    // 结构化查询可以显式看回收站。
    LibraryQuery q;
    q.onlyTrashed = true;
    QCOMPARE(lib.query(q).size(), 1);
}

void BibManageTest::updateCitationAddRemove() {
    const QString source = QStringLiteral("正文 \\cite{a2020} 结束。");
    bool found = false;
    const CiteOccurrence occ = CitationService::citationAt(source, source.indexOf(QStringLiteral("a2020")), &found);
    QVERIFY(found);

    const auto added = CitationService::updateCitation(source, occ, {QStringLiteral("b2021")});
    QCOMPARE(added.first, QStringLiteral("正文 \\cite{a2020,b2021} 结束。"));

    bool found2 = false;
    const CiteOccurrence occ2 = CitationService::citationAt(added.first, 3, &found2);
    QVERIFY(found2);
    const auto removed = CitationService::updateCitation(added.first, occ2, {},
                                                         {QStringLiteral("a2020")});
    QCOMPARE(removed.first, QStringLiteral("正文 \\cite{b2021} 结束。"));

    // 过期位置不应改坏文档。
    const auto stale = CitationService::updateCitation(added.first, occ, {QStringLiteral("x")});
    QCOMPARE(stale.first, added.first);
}

void BibManageTest::updateCitationRemovesEmptyCommand() {
    const QString source = QStringLiteral("正文 \\cite{a2020} 结束。");
    bool found = false;
    const CiteOccurrence occ = CitationService::citationAt(source, 3, &found);
    QVERIFY(found);

    const auto emptied = CitationService::updateCitation(source, occ, {}, {QStringLiteral("a2020")});
    QCOMPARE(emptied.first, QStringLiteral("正文  结束。"));
    QVERIFY(!emptied.first.contains(QStringLiteral("\\cite{}")));
}

void BibManageTest::removeAndRenameKeyInCitations() {
    const QString source = QStringLiteral(
        "一 \\cite{a2020}。\n二 \\citep{a2020,b2021}。\n三 \\cite{b2021}。\n");

    const auto removed = CitationService::removeKeyFromCitations(source, QStringLiteral("a2020"));
    QCOMPARE(removed.second, 2);
    QVERIFY(!removed.first.contains(QStringLiteral("a2020")));
    QVERIFY(removed.first.contains(QStringLiteral("\\cite{b2021}")));

    const auto renamed = CitationService::renameKeyInCitations(source, QStringLiteral("b2021"),
                                                               QStringLiteral("beta2021"));
    QCOMPARE(renamed.second, 2);
    QVERIFY(!renamed.first.contains(QStringLiteral("b2021}")));
    QVERIFY(renamed.first.contains(QStringLiteral("beta2021")));
}

void BibManageTest::collectCitedOrder() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    lib.load();

    const QString source = QStringLiteral("先 \\cite{b2021}，后 \\cite{a2020,missing}。");
    const CitationService::CitedBibliography cited = CitationService::collectCited(source, lib);

    QCOMPARE(cited.entries.size(), 2);
    // 按正文首次出现顺序，而不是 key 字典序。
    QCOMPARE(cited.entries.first().key, QStringLiteral("b2021"));
    QCOMPARE(cited.missingKeys, QStringList{QStringLiteral("missing")});
    QVERIFY(cited.uncitedKeys.isEmpty());
}

void BibManageTest::bibliographyPreviewReportsMissing() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("library.bib"));
    writeText(path, QString::fromUtf8(kBib));

    LocalLibrary lib(path);
    lib.load();

    const QString source = QStringLiteral("\\cite{b2021} \\cite{missing}");
    const CitationService::BibliographyPreview preview =
        CitationService::bibliographyPreview(source, lib, QStringLiteral("gbt7714"));

    QCOMPARE(preview.entryCount, 1);
    QVERIFY(!preview.ok());
    QCOMPARE(preview.missingKeys, QStringList{QStringLiteral("missing")});
    QVERIFY(preview.text.contains(QStringLiteral("断链")));
    QVERIFY(!preview.text.isEmpty());
}

QTEST_MAIN(BibManageTest)
#include "test_bib_manage.moc"
