#include <QtTest>

#include "DocumentModel.h"
#include "FormatCommands.h"

using namespace paper;

class TestFormat : public QObject {
    Q_OBJECT

private slots:
    void toggleBoldWrapAndUnwrap();
    void toggleEmptySelectionInsertsCaretInside();
    void toggleMixedDoesNotDelete();
    void escapeBraces();
    void headingReplace();
    void sizeAndColorGroups();
    void alignmentAndListWrap();
    void paragraphFormattingIsIdempotent();
    void formatUndoSingleStep();
    void styledRoundtrip();
    void tableImageProtected();
};

void TestFormat::toggleBoldWrapAndUnwrap() {
    const QString src = QStringLiteral("abc");
    const FormatResult wrapped = FormatCommands::toggleInline(src, 0, 3, QStringLiteral("textbf"));
    QVERIFY(wrapped.ok);
    QCOMPARE(wrapped.newSource, QStringLiteral("\\textbf{abc}"));
    QCOMPARE(wrapped.cursorAfter, 11);

    const FormatResult unwrapped =
        FormatCommands::toggleInline(wrapped.newSource, 0, wrapped.newSource.size(),
                                     QStringLiteral("textbf"));
    QVERIFY(unwrapped.ok);
    QCOMPARE(unwrapped.newSource, src);
    QCOMPARE(unwrapped.selectionAfter, 3);

    QCOMPARE(FormatCommands::inlineState(wrapped.newSource, 0, wrapped.newSource.size(),
                                         QStringLiteral("textbf")), Tri::On);
    QCOMPARE(FormatCommands::inlineState(src, 0, 3, QStringLiteral("textbf")), Tri::Off);
}

void TestFormat::toggleEmptySelectionInsertsCaretInside() {
    const FormatResult r = FormatCommands::toggleInline(QStringLiteral("abc"), 1, 0,
                                                         QStringLiteral("textbf"));
    QVERIFY(r.ok);
    QCOMPARE(r.newSource, QStringLiteral("a\\textbf{}bc"));
    QCOMPARE(r.cursorAfter, 9); // 花括号之间
}

void TestFormat::toggleMixedDoesNotDelete() {
    const QString src = QStringLiteral("a \\textbf{bc} d");
    const FormatResult r = FormatCommands::toggleInline(src, 0, src.size(),
                                                         QStringLiteral("emph"));
    QVERIFY(r.ok);
    QVERIFY(r.newSource.size() > src.size());
    QVERIFY(r.newSource.contains(QStringLiteral("\\emph{")));
    QCOMPARE(FormatCommands::inlineState(src, 0, src.size(), QStringLiteral("textbf")),
             Tri::Mixed);
}

void TestFormat::escapeBraces() {
    QCOMPARE(FormatCommands::escapeBraces(QStringLiteral("a}b")),
             QStringLiteral("a\\}b"));
    QCOMPARE(FormatCommands::escapeBraces(QStringLiteral("a\\}b")),
             QStringLiteral("a\\}b"));
}

void TestFormat::headingReplace() {
    const QString src = QStringLiteral("\\section{绪论}\n正文");
    const FormatResult r = FormatCommands::setHeading(src, 3, 0, 2);
    QVERIFY(r.ok);
    QVERIFY(r.newSource.contains(QStringLiteral("\\subsection{绪论}")));
    QVERIFY(!r.newSource.contains(QStringLiteral("\\section{绪论}")));
    QVERIFY(r.newSource.contains(QStringLiteral("正文")));

    const FormatResult plain = FormatCommands::setHeading(r.newSource, 5, 0, 0);
    QVERIFY(plain.ok);
    QVERIFY(plain.newSource.contains(QStringLiteral("绪论")));
    QVERIFY(!plain.newSource.contains(QStringLiteral("\\subsection")));
}

void TestFormat::sizeAndColorGroups() {
    const FormatResult size = FormatCommands::setSize(QStringLiteral("abc"), 0, 3, 14);
    QVERIFY(size.ok);
    QVERIFY(size.newSource.contains(QStringLiteral("\\fontsize{14}{17}\\selectfont")));

    const QString doc = QStringLiteral("\\documentclass{article}\nabc\n\\end{document}\n");
    const FormatResult color = FormatCommands::setColor(doc, doc.indexOf(QStringLiteral("abc")),
                                                        3, QStringLiteral("FF0000"));
    QVERIFY(color.ok);
    QVERIFY(color.newSource.contains(QStringLiteral("\\textcolor[HTML]{FF0000}{abc}")));
    QVERIFY(color.newSource.contains(QStringLiteral("\\usepackage{xcolor}")));
}

void TestFormat::alignmentAndListWrap() {
    const FormatResult align =
        FormatCommands::setAlignment(QStringLiteral("abc"), 0, 3, QStringLiteral("center"));
    QVERIFY(align.ok);
    QVERIFY(align.newSource.contains(QStringLiteral("\\begin{center}\nabc\n\\end{center}")));

    const QString twoLines = QStringLiteral("第一行\n第二行");
    const FormatResult list = FormatCommands::wrapList(twoLines, 0, twoLines.size(), true);
    QVERIFY(list.ok);
    QVERIFY(list.newSource.contains(QStringLiteral("\\begin{enumerate}")));
    QVERIFY(list.newSource.contains(QStringLiteral("\\item 第一行")));
    QVERIFY(list.newSource.contains(QStringLiteral("\\item 第二行")));
    QVERIFY(list.newSource.contains(QStringLiteral("\\end{enumerate}")));
}

void TestFormat::paragraphFormattingIsIdempotent() {
    const QString src = QStringLiteral("\\documentclass{article}\n\\begin{document}\nabc\n\\end{document}\n");

    const FormatResult j = FormatCommands::toggleAlignment(src, src.indexOf(QStringLiteral("abc")),
                                                           3, QStringLiteral("justify"));
    QVERIFY(j.ok);
    QVERIFY(j.newSource.contains(QStringLiteral("\\begin{justifying}\nabc\n\\end{justifying}")));
    QVERIFY(j.newSource.contains(QStringLiteral("\\usepackage{ragged2e}")));
    const FormatResult jOff = FormatCommands::toggleAlignment(j.newSource,
        j.newSource.indexOf(QStringLiteral("abc")), 3, QStringLiteral("justify"));
    QVERIFY(jOff.ok);
    QVERIFY(!jOff.newSource.contains(QStringLiteral("justifying")));
    QVERIFY(jOff.newSource.contains(QStringLiteral("abc")));

    const FormatResult ls = FormatCommands::setLineSpacing(src, 1.5);
    QVERIFY(ls.ok);
    QVERIFY(ls.newSource.contains(QStringLiteral("\\linespread{1.50}\\selectfont")));
    const FormatResult ls2 = FormatCommands::setLineSpacing(ls.newSource, 2.0);
    QVERIFY(ls2.ok);
    QVERIFY(ls2.newSource.contains(QStringLiteral("\\linespread{2.00}\\selectfont")));
    QVERIFY(!ls2.newSource.contains(QStringLiteral("1.50")));

    const FormatResult ps = FormatCommands::setParagraphSpacing(src, 6);
    QVERIFY(ps.ok);
    QVERIFY(ps.newSource.contains(QStringLiteral("\\parskip=6.0pt")));
    const FormatResult ps2 = FormatCommands::setParagraphSpacing(ps.newSource, 9);
    QVERIFY(ps2.ok);
    QVERIFY(ps2.newSource.contains(QStringLiteral("\\parskip=9.0pt")));
    QVERIFY(!ps2.newSource.contains(QStringLiteral("6.0pt")));

    const QString list = QStringLiteral("\\begin{itemize}\n\\item a\n\\item b\n\\end{itemize}");
    const FormatResult off = FormatCommands::toggleList(list, 0, list.size(), false);
    QVERIFY(off.ok);
    QVERIFY(!off.newSource.contains(QStringLiteral("\\begin{itemize}")));
    QVERIFY(!off.newSource.contains(QStringLiteral("\\item")));
    QVERIFY(off.newSource.contains(QStringLiteral("a\nb")));
}

void TestFormat::formatUndoSingleStep() {
    DocumentModel doc;
    doc.replaceAll(QStringLiteral("abc"), QStringLiteral("init"));
    const FormatResult r = FormatCommands::toggleInline(doc.source(), 0, 3,
                                                         QStringLiteral("textbf"));
    doc.replaceAll(r.newSource, r.label);
    QCOMPARE(doc.source(), QStringLiteral("\\textbf{abc}"));
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), QStringLiteral("abc"));
    QVERIFY(doc.redo());
    QCOMPARE(doc.source(), QStringLiteral("\\textbf{abc}"));
}

void TestFormat::styledRoundtrip() {
    const QString src = QStringLiteral(
        "\\documentclass{article}\n\\begin{document}\n"
        "{\\fontsize{14}{17}\\selectfont 大字} 与 \\textcolor[HTML]{FF0000}{红字}\n"
        "\\end{document}\n");
    DocumentModel doc;
    doc.replaceAll(src, QStringLiteral("init"));
    const Projection p = doc.project();
    QVERIFY(!p.viewText.contains(QStringLiteral("\\fontsize")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\textcolor")));
    QCOMPARE(p.charStyles.size(), p.viewText.size());

    bool hasSize = false;
    bool hasColor = false;
    for (int i = 0; i < p.viewText.size(); ++i) {
        if (p.viewText.at(i) == QStringLiteral("大") && p.charStyles.at(i).sizePt == 14) {
            hasSize = true;
        }
        if (p.viewText.at(i) == QStringLiteral("红") &&
            p.charStyles.at(i).colorHex == QStringLiteral("FF0000")) {
            hasColor = true;
        }
    }
    QVERIFY(hasSize);
    QVERIFY(hasColor);

    for (int i = 0; i < 3; ++i) doc.replaceAll(doc.source(), QStringLiteral("rebuild"));
    QCOMPARE(doc.source(), src);
}

void TestFormat::tableImageProtected() {
    const QString src = QStringLiteral(
        "\\begin{document}\n"
        "\\begin{tabular}{lcc}a & b \\\\ c & d\\end{tabular}\n"
        "\\includegraphics[width=0.5\\textwidth]{fig.png}\n"
        "\\end{document}\n");
    DocumentModel doc;
    doc.replaceAll(src, QStringLiteral("init"));
    const Projection p = doc.project();
    QVERIFY(p.viewText.contains(QStringLiteral("▦ 表格(lcc)")));
    QVERIFY(p.viewText.contains(QStringLiteral("▧ 图片(fig.png)")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\begin{tabular}")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\includegraphics")));

    const int chip = p.viewText.indexOf(QStringLiteral("▦"));
    QVERIFY(chip >= 0);
    QVERIFY(!doc.applyViewEdit(chip, 0, QStringLiteral("X")));
    QCOMPARE(doc.source(), src);

    for (int i = 0; i < 2; ++i) doc.replaceAll(doc.source(), QStringLiteral("rebuild"));
    QCOMPARE(doc.source(), src);
}

QTEST_MAIN(TestFormat)
#include "test_format.moc"
