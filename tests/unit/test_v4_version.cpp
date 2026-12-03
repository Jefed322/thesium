#include <QtTest>

#include "TextDiff.h"
#include "TextMerge.h"
#include "VersionStore.h"

#include <QTemporaryDir>

using namespace paper;

class TestV4Version : public QObject {
    Q_OBJECT

private slots:
    // TextMerge
    void mergeDifferentLinesNoConflict();
    void mergeSameLineConflict();
    void mergeOneSideUnchanged();
    void mergeMultiLineInsertAndDelete();
    void mergeTrailingNewline();
    void mergeLargeFallback();
    // VersionStore
    void versionCreateAutoParent();
    void versionExplicitParentBranch();
    void versionBranchesHeadsChildren();
    void versionCreateMerge();
    void versionPruneKeepsReferencedParent();
};

// ---------------------------------------------------------------- TextMerge

void TestV4Version::mergeDifferentLinesNoConflict() {
    const QString base = QStringLiteral("line1\nline2\nline3\nline4\nline5\n");
    const QString local = QStringLiteral("line1 LOCAL\nline2\nline3\nline4\nline5\n");
    const QString remote = QStringLiteral("line1\nline2\nline3\nline4\nline5 REMOTE\n");

    const MergeResult r = TextMerge::mergeThreeWay(base, local, remote);
    QVERIFY(!r.hasConflict);
    QVERIFY(r.conflicts.isEmpty());
    QVERIFY(r.text.contains(QStringLiteral("line1 LOCAL")));
    QVERIFY(r.text.contains(QStringLiteral("line5 REMOTE")));
    QVERIFY(!r.text.contains(QStringLiteral("<<<<<<<")));
}

void TestV4Version::mergeSameLineConflict() {
    const MergeResult r = TextMerge::mergeThreeWay(
        QStringLiteral("a\nb\nc\n"),
        QStringLiteral("a\nLOCAL\nc\n"),
        QStringLiteral("a\nREMOTE\nc\n"));

    QVERIFY(r.hasConflict);
    QCOMPARE(r.conflicts.size(), 1);
    QVERIFY(r.text.contains(QStringLiteral("<<<<<<< LOCAL")));
    QVERIFY(r.text.contains(QStringLiteral("=======")));
    QVERIFY(r.text.contains(QStringLiteral(">>>>>>> REMOTE")));
    const MergeConflict c = r.conflicts.first();
    QCOMPARE(c.baseText, QStringLiteral("b"));
    QCOMPARE(c.localText, QStringLiteral("LOCAL"));
    QCOMPARE(c.remoteText, QStringLiteral("REMOTE"));
    QVERIFY(c.startLine >= 1);
    QVERIFY(c.endLine >= c.startLine);
}

void TestV4Version::mergeOneSideUnchanged() {
    const QString base = QStringLiteral("a\nb\nc\n");
    const QString changed = QStringLiteral("a\nB\nc\n");

    const MergeResult onlyRemote = TextMerge::mergeThreeWay(base, base, changed);
    QVERIFY(!onlyRemote.hasConflict);
    QCOMPARE(onlyRemote.text, changed);

    const MergeResult onlyLocal = TextMerge::mergeThreeWay(base, changed, base);
    QVERIFY(!onlyLocal.hasConflict);
    QCOMPARE(onlyLocal.text, changed);

    const MergeResult both = TextMerge::mergeThreeWay(base, changed, changed);
    QVERIFY(!both.hasConflict);
    QCOMPARE(both.text, changed);
}

void TestV4Version::mergeMultiLineInsertAndDelete() {
    // 本地插入两行，远端在另一区域删除一行 → 自动合并。
    const MergeResult insertDelete = TextMerge::mergeThreeWay(
        QStringLiteral("a\nb\nc\nd\ne\nf\n"),
        QStringLiteral("a\nb\nX\nY\nc\nd\ne\nf\n"),
        QStringLiteral("a\nb\nc\ne\nf\n"));
    QVERIFY(!insertDelete.hasConflict);
    QCOMPARE(insertDelete.text, QStringLiteral("a\nb\nX\nY\nc\ne\nf\n"));

    // 本地删除两行，远端在另一区域改一行 → 自动合并。
    const MergeResult deleteChange = TextMerge::mergeThreeWay(
        QStringLiteral("a\nb\nc\nd\ne\nf\n"),
        QStringLiteral("a\nd\ne\nf\n"),
        QStringLiteral("a\nb\nc\nd\nE\nf\n"));
    QVERIFY(!deleteChange.hasConflict);
    QCOMPARE(deleteChange.text, QStringLiteral("a\nd\nE\nf\n"));
}

void TestV4Version::mergeTrailingNewline() {
    // 末尾换行随远端追加保留。
    const MergeResult withNl = TextMerge::mergeThreeWay(
        QStringLiteral("a\nb\n"), QStringLiteral("a\nb\n"), QStringLiteral("a\nb\nc\n"));
    QVERIFY(!withNl.hasConflict);
    QCOMPARE(withNl.text, QStringLiteral("a\nb\nc\n"));

    // 无末尾换行也保持无末尾换行。
    const MergeResult noNl = TextMerge::mergeThreeWay(
        QStringLiteral("a\nb"), QStringLiteral("a\nb"), QStringLiteral("a\nb\nc"));
    QVERIFY(!noNl.hasConflict);
    QCOMPARE(noNl.text, QStringLiteral("a\nb\nc"));

    // 空文档 + 单侧追加：不应凭空多出末尾换行。
    const MergeResult emptyBase = TextMerge::mergeThreeWay(
        QString(), QString(), QStringLiteral("x"));
    QVERIFY(!emptyBase.hasConflict);
    QCOMPARE(emptyBase.text, QStringLiteral("x"));

    // 冲突块之后仍保留文本原有的末尾换行。
    const MergeResult conflict = TextMerge::mergeThreeWay(
        QStringLiteral("a\n"), QStringLiteral("x\n"), QStringLiteral("y\n"));
    QVERIFY(conflict.hasConflict);
    QVERIFY(conflict.text.endsWith(QLatin1Char('\n')));
}

void TestV4Version::mergeLargeFallback() {
    QString base;
    QString local;
    QString remote;
    const int n = TextDiff::kMaxLcsLines + 5;
    for (int i = 0; i < n; ++i) {
        base += QStringLiteral("L%1\n").arg(i);
        local += (i == 3) ? QStringLiteral("LOCAL\n") : QStringLiteral("L%1\n").arg(i);
        remote += (i == 4) ? QStringLiteral("REMOTE\n") : QStringLiteral("L%1\n").arg(i);
    }
    const MergeResult r = TextMerge::mergeThreeWay(base, local, remote);
    QVERIFY(r.hasConflict);
    QCOMPARE(r.conflicts.size(), 1);
    QCOMPARE(r.conflicts.first().baseText, base);
    QVERIFY(r.text.contains(QStringLiteral("<<<<<<< LOCAL")));
    QVERIFY(r.text.contains(QStringLiteral(">>>>>>> REMOTE")));
}

// ------------------------------------------------------------ VersionStore

void TestV4Version::versionCreateAutoParent() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());

    // 旧签名 4 参数调用保持兼容：自动以 main 分支最新为父。
    const VersionRecord v1 = store.create(QStringLiteral("doc.tex"),
                                          QStringLiteral("a"), QStringLiteral("init"));
    const VersionRecord v2 = store.create(QStringLiteral("doc.tex"),
                                          QStringLiteral("b"), QStringLiteral("second"));
    QVERIFY(v1.parents.isEmpty());                 // 首个版本无父
    QCOMPARE(v2.parents.size(), 1);
    QCOMPARE(v2.parents.first(), v1.id);
    QCOMPARE(v2.branch, QStringLiteral("main"));
    QVERIFY(!v2.isMerge);

    const VersionRecord loaded = store.get(QStringLiteral("doc.tex"), v2.id);
    QCOMPARE(loaded.parents.size(), 1);
    QCOMPARE(loaded.parents.first(), v1.id);
    QCOMPARE(loaded.branch, QStringLiteral("main"));
}

void TestV4Version::versionExplicitParentBranch() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());

    const VersionRecord root = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("base"), QStringLiteral("root"));
    const VersionRecord feat = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("feat"), QStringLiteral("feature"),
                                            50, {root.id}, QStringLiteral("feature"));
    QCOMPARE(feat.parents.size(), 1);
    QCOMPARE(feat.parents.first(), root.id);
    QCOMPARE(feat.branch, QStringLiteral("feature"));

    const VersionRecord loaded = store.get(QStringLiteral("doc.tex"), feat.id);
    QCOMPARE(loaded.parents.first(), root.id);
    QCOMPARE(loaded.branch, QStringLiteral("feature"));
    QVERIFY(!loaded.isMerge);
}

void TestV4Version::versionBranchesHeadsChildren() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());

    const VersionRecord root = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("base"), QStringLiteral("root"));
    const VersionRecord feat = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("feat"), QStringLiteral("feature"),
                                            50, {root.id}, QStringLiteral("feature"));
    const VersionRecord main2 = store.create(QStringLiteral("doc.tex"),
                                             QStringLiteral("main2"), QStringLiteral("main2"));

    const QStringList branches = store.branches(QStringLiteral("doc.tex"));
    QCOMPARE(branches.size(), 2);
    QVERIFY(branches.contains(QStringLiteral("main")));
    QVERIFY(branches.contains(QStringLiteral("feature")));

    const QVector<VersionRecord> heads = store.heads(QStringLiteral("doc.tex"));
    QCOMPARE(heads.size(), 2);
    QString headMain;
    QString headFeature;
    for (const VersionRecord& h : heads) {
        if (h.branch == QStringLiteral("main")) headMain = h.id;
        if (h.branch == QStringLiteral("feature")) headFeature = h.id;
    }
    QCOMPARE(headMain, main2.id);
    QCOMPARE(headFeature, feat.id);

    const QVector<VersionRecord> kids = store.children(QStringLiteral("doc.tex"), root.id);
    QCOMPARE(kids.size(), 2);
    QStringList kidIds;
    for (const VersionRecord& k : kids) kidIds.append(k.id);
    QVERIFY(kidIds.contains(feat.id));
    QVERIFY(kidIds.contains(main2.id));
}

void TestV4Version::versionCreateMerge() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());

    const VersionRecord root = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("base"), QStringLiteral("root"));
    const VersionRecord feat = store.create(QStringLiteral("doc.tex"),
                                            QStringLiteral("feat"), QStringLiteral("f"),
                                            50, {root.id}, QStringLiteral("feature"));
    const VersionRecord main2 = store.create(QStringLiteral("doc.tex"),
                                             QStringLiteral("main2"), QStringLiteral("m"));

    const VersionRecord merged = store.createMerge(QStringLiteral("doc.tex"),
                                                   QStringLiteral("merged"), QStringLiteral("merge"),
                                                   feat.id, main2.id);
    const QStringList expected{feat.id, main2.id};
    QVERIFY(merged.isMerge);
    QCOMPARE(merged.branch, QStringLiteral("feature"));
    QCOMPARE(merged.parents, expected);

    const VersionRecord loaded = store.get(QStringLiteral("doc.tex"), merged.id);
    QVERIFY(loaded.isMerge);
    QCOMPARE(loaded.branch, QStringLiteral("feature"));
    QCOMPARE(loaded.parents, expected);
    QCOMPARE(loaded.source, QStringLiteral("merged"));
}

void TestV4Version::versionPruneKeepsReferencedParent() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    VersionStore store(dir.path());

    const VersionRecord root = store.create(QStringLiteral("doc"),
                                            QStringLiteral("root"), QStringLiteral("root"));
    store.create(QStringLiteral("doc"), QStringLiteral("v2"), QString());
    store.create(QStringLiteral("doc"), QStringLiteral("v3"), QString());
    store.create(QStringLiteral("doc"), QStringLiteral("v4"), QString());

    // 最新创建的跨分支版本引用了最旧的 root；maxKeep=2 时 root 仍应作为锚点保留。
    const VersionRecord feat = store.create(QStringLiteral("doc"),
                                            QStringLiteral("feat"), QStringLiteral("feat"),
                                            2, {root.id}, QStringLiteral("feature"));

    const QVector<VersionRecord> list = store.list(QStringLiteral("doc"));
    QCOMPARE(list.size(), 3);  // feat + v4 + root(anchor)

    const VersionRecord anchor = store.get(QStringLiteral("doc"), root.id);
    QCOMPARE(anchor.id, root.id);
    QCOMPARE(anchor.source, QStringLiteral("root"));
    QVERIFY(anchor.isAnchor);

    QVERIFY(store.get(QStringLiteral("doc"), feat.id).id == feat.id);
    QStringList kidIds;
    for (const VersionRecord& k : store.children(QStringLiteral("doc"), root.id)) {
        kidIds.append(k.id);
    }
    QVERIFY(kidIds.contains(feat.id));
}

QTEST_MAIN(TestV4Version)
#include "test_v4_version.moc"
