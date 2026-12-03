#include <QtTest>

#include "DocumentModel.h"
#include "RevisionCodec.h"

using namespace paper;

class TestRevisionCodec : public QObject {
    Q_OBJECT

private slots:
    void hasMarksAndParse();
    void preambleIdempotent();
    void markInsertRoundtrip();
    void markDeleteRoundtrip();
    void acceptRejectInsert();
    void acceptRejectDelete();
    void acceptsMultipleMarks();
    void escapedArguments();
    void documentModelUndo();
    void opaqueSourceUntouched();
    void sourceMapRendersRevisionText();
};

void TestRevisionCodec::hasMarksAndParse() {
    const QString plain = QStringLiteral("\\begin{document}Hello\\end{document}");
    QVERIFY(!RevisionCodec::hasMarks(plain));
    QCOMPARE(RevisionCodec::parse(plain).size(), 0);

    const QString marked = QStringLiteral(
        "\\begin{document}A\\tsins{r1|alice}{new}B\\tsdel{r2|bob}{old}C\\end{document}");
    QVERIFY(RevisionCodec::hasMarks(marked));
    const QVector<RevisionMark> marks = RevisionCodec::parse(marked);
    QCOMPARE(marks.size(), 2);
    QCOMPARE(marks.at(0).kind, RevisionMark::Kind::Insert);
    QCOMPARE(marks.at(0).id, QStringLiteral("r1"));
    QCOMPARE(marks.at(0).author, QStringLiteral("alice"));
    QCOMPARE(marks.at(0).text, QStringLiteral("new"));
    QCOMPARE(marks.at(1).kind, RevisionMark::Kind::Delete);
    QCOMPARE(marks.at(1).id, QStringLiteral("r2"));
    QCOMPARE(marks.at(1).text, QStringLiteral("old"));

    RevisionMark found;
    QVERIFY(RevisionCodec::find(marked, QStringLiteral("r2"), &found));
    QCOMPARE(found.text, QStringLiteral("old"));
    QVERIFY(!RevisionCodec::find(marked, QStringLiteral("missing")));
}

void TestRevisionCodec::preambleIdempotent() {
    const QString doc = QStringLiteral(
        "\\documentclass{article}\n\\begin{document}Hi\\end{document}");
    const RevisionEdit first = RevisionCodec::ensurePreamble(doc);
    QVERIFY(first.valid);
    QVERIFY(first.source.contains(QStringLiteral("\\providecommand{\\tsins}")));
    QVERIFY(first.source.contains(QStringLiteral("\\providecommand{\\tsdel}")));
    QVERIFY(first.source.indexOf(QStringLiteral("\\providecommand")) <
            first.source.indexOf(QStringLiteral("\\begin{document}")));

    const RevisionEdit second = RevisionCodec::ensurePreamble(first.source);
    QVERIFY(!second.valid);
    QCOMPARE(RevisionCodec::ensurePreambleSource(first.source), first.source);
    QCOMPARE(first.source.count(QStringLiteral("\\providecommand{\\tsins}")), 1);
}

void TestRevisionCodec::markInsertRoundtrip() {
    const QString doc = QStringLiteral("\\begin{document}AB\\end{document}");
    const int pos = doc.indexOf(QLatin1Char('A')) + 1;
    const RevisionEdit edit = RevisionCodec::markInsert(doc, pos,
        QStringLiteral("X"), QStringLiteral("r1"), QStringLiteral("alice"));
    QVERIFY(edit.valid);
    QVERIFY(edit.source.contains(QStringLiteral("\\tsins{r1|alice}{X}")));
    QVERIFY(edit.source.contains(QStringLiteral("\\providecommand{\\tsins}")));

    RevisionMark mark;
    QVERIFY(RevisionCodec::find(edit.source, QStringLiteral("r1"), &mark));
    QCOMPARE(mark.text, QStringLiteral("X"));
    QCOMPARE(mark.textStart, edit.source.indexOf(QStringLiteral("{X}")) + 1);
}

void TestRevisionCodec::markDeleteRoundtrip() {
    const QString doc = QStringLiteral("\\begin{document}Hello\\end{document}");
    const int pos = doc.indexOf(QStringLiteral("Hello"));
    const RevisionEdit edit = RevisionCodec::markDelete(doc, pos, 5,
        QStringLiteral("r2"), QStringLiteral("bob"));
    QVERIFY(edit.valid);
    QVERIFY(edit.source.contains(QStringLiteral("\\tsdel{r2|bob}{Hello}")));
    QVERIFY(edit.source.contains(QStringLiteral("\\begin{document}")));

    RevisionMark mark;
    QVERIFY(RevisionCodec::find(edit.source, QStringLiteral("r2"), &mark));
    QCOMPARE(mark.text, QStringLiteral("Hello"));
}

void TestRevisionCodec::acceptRejectInsert() {
    const QString marked = QStringLiteral(
        "\\begin{document}A\\tsins{r1|alice}{new}B\\end{document}");
    const RevisionEdit accepted = RevisionCodec::accept(marked, QStringLiteral("r1"));
    QVERIFY(accepted.valid);
    QCOMPARE(accepted.inserted, QStringLiteral("new"));
    QVERIFY(accepted.source.contains(QStringLiteral("AnewB")));
    QVERIFY(!RevisionCodec::hasMarks(accepted.source));

    const RevisionEdit rejected = RevisionCodec::reject(marked, QStringLiteral("r1"));
    QVERIFY(rejected.valid);
    QCOMPARE(rejected.inserted, QString());
    QVERIFY(rejected.source.contains(QStringLiteral("AB")));
    QVERIFY(!RevisionCodec::hasMarks(rejected.source));
}

void TestRevisionCodec::acceptRejectDelete() {
    const QString marked = QStringLiteral(
        "\\begin{document}A\\tsdel{r2|bob}{old}B\\end{document}");
    const RevisionEdit accepted = RevisionCodec::accept(marked, QStringLiteral("r2"));
    QVERIFY(accepted.valid);
    QCOMPARE(accepted.inserted, QString());
    QVERIFY(accepted.source.contains(QStringLiteral("AB")));
    QVERIFY(!RevisionCodec::hasMarks(accepted.source));

    const RevisionEdit rejected = RevisionCodec::reject(marked, QStringLiteral("r2"));
    QVERIFY(rejected.valid);
    QCOMPARE(rejected.inserted, QStringLiteral("old"));
    QVERIFY(rejected.source.contains(QStringLiteral("AoldB")));
    QVERIFY(!RevisionCodec::hasMarks(rejected.source));
}

void TestRevisionCodec::acceptsMultipleMarks() {
    const QString marked = QStringLiteral(
        "\\begin{document}\\tsins{r1|a}{1}X\\tsdel{r2|b}{2}\\end{document}");
    const QVector<RevisionEdit> edits = RevisionCodec::acceptAll(marked);
    QCOMPARE(edits.size(), 2);
    // 按位置降序返回，便于调用方依次应用
    QVERIFY(edits.at(0).pos > edits.at(1).pos);
    QString source = marked;
    for (const RevisionEdit& edit : edits) {
        source = source.left(edit.pos) + edit.inserted + source.mid(edit.pos + edit.removed);
    }
    QVERIFY(source.contains(QStringLiteral("1X")));
    QVERIFY(!RevisionCodec::hasMarks(source));
}

void TestRevisionCodec::escapedArguments() {
    const QString marked = QStringLiteral(
        "\\begin{document}\\tsins{r\\{1\\}|a|b}{text}\\end{document}");
    const QVector<RevisionMark> marks = RevisionCodec::parse(marked);
    QCOMPARE(marks.size(), 1);
    QCOMPARE(marks.at(0).id, QStringLiteral("r{1}"));
    QCOMPARE(marks.at(0).author, QStringLiteral("a|b"));
}

void TestRevisionCodec::documentModelUndo() {
    DocumentModel model(QStringLiteral("\\begin{document}Hello\\end{document}"));
    const int pos = model.source().indexOf(QStringLiteral("Hello"));
    const RevisionEdit edit = RevisionCodec::markDelete(model.source(), pos, 5,
        QStringLiteral("r1"), QStringLiteral("alice"));
    QVERIFY(edit.valid);
    model.applyEdit(edit.pos, edit.removed, edit.inserted, edit.label);
    QVERIFY(RevisionCodec::hasMarks(model.source()));

    QVERIFY(model.undo());
    QVERIFY(!RevisionCodec::hasMarks(model.source()));
    QVERIFY(model.source().contains(QStringLiteral("Hello")));
    QVERIFY(model.redo());
    QVERIFY(RevisionCodec::hasMarks(model.source()));
}

void TestRevisionCodec::opaqueSourceUntouched() {
    // 标记之外的 opaque 片段（TikZ）必须逐字节保留。
    const QString source = QStringLiteral(
        "\\begin{document}\\begin{tikzpicture}\\draw (0,0)--(1,1);\\end{tikzpicture}Hi\\end{document}");
    const RevisionEdit edit = RevisionCodec::markInsert(source, source.indexOf(QStringLiteral("Hi")),
        QStringLiteral("!"), QStringLiteral("r1"), QStringLiteral("a"));
    QVERIFY(edit.valid);
    QVERIFY(edit.source.contains(QStringLiteral("\\draw (0,0)--(1,1);")));
    QVERIFY(edit.source.contains(QStringLiteral("{!}Hi")));
}

void TestRevisionCodec::sourceMapRendersRevisionText() {
    const QString source = QStringLiteral(
        "\\documentclass{article}\n\\providecommand{\\tsins}[2]{#2}\n"
        "\\providecommand{\\tsdel}[2]{}\n\\begin{document}"
        "A\\tsins{r1|alice}{NEW}\\tsdel{r2|bob}{OLD}B\\end{document}");
    DocumentModel model(source);
    const Projection& p = model.project();

    // 修订文本可见，宏壳不裸露
    QVERIFY(p.viewText.contains(QStringLiteral("NEW")));
    QVERIFY(p.viewText.contains(QStringLiteral("OLD")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\tsins")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\tsdel")));
    QVERIFY(p.viewText.contains(QStringLiteral("A")));
    QVERIFY(p.viewText.contains(QStringLiteral("B")));

    // 两种修订着色不同
    const int newAt = p.viewText.indexOf(QStringLiteral("NEW"));
    const int oldAt = p.viewText.indexOf(QStringLiteral("OLD"));
    QVERIFY(newAt >= 0 && oldAt >= 0);
    QVERIFY(p.charStyles.size() == p.viewText.size());
    QVERIFY(p.charStyles.at(newAt).colorHex != p.charStyles.at(oldAt).colorHex);

    // 源码往返：每个修订字符都能映射回源码
    QVERIFY(p.viewToSource.size() == p.viewText.size());
    for (int i = newAt; i < newAt + 3; ++i) {
        const int srcOff = p.viewToSource.at(i);
        QVERIFY(srcOff >= 0 && srcOff < source.size());
        QCOMPARE(source.mid(srcOff, 1), p.viewText.mid(i, 1));
    }
}
QTEST_MAIN(TestRevisionCodec)
#include "test_revision_codec.moc"
