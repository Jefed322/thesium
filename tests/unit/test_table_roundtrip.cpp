#include <QtTest/QtTest>

#include "TableAst.h"

using namespace paper;

class TestTableRoundtrip : public QObject {
    Q_OBJECT

private slots:
    void simpleTable();
    void multiColumn();
    void multiRow();
    void nestedTable();
    void booktabs();
    void replaceCellKeepsRaw();
    void structuralEdits();
    void unsupportedRawEscape();
};

void TestTableRoundtrip::simpleTable() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{|c|c|}\n\\hline\nA & B \\\\\nC & D \\\\\n\\hline\n\\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    QVERIFY(!g.hasUnsupported);
    QCOMPARE(g.rows, 2);
    QCOMPARE(g.cols, 2);
    QCOMPARE(g.cells.size(), 4);
    QCOMPARE(g.colSpec, QStringLiteral("{|c|c|}"));
    QCOMPARE(toLatex(g), src);                    // 逐字节往返
    QCOMPARE(g.cells.at(0).raw, QStringLiteral("A "));
    QCOMPARE(g.cells.at(1).raw, QStringLiteral(" B "));
    QCOMPARE(g.cells.at(2).raw, QStringLiteral("\nC "));
    QCOMPARE(g.cells.at(3).raw, QStringLiteral(" D "));
}

void TestTableRoundtrip::multiColumn() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{ccc}\\multicolumn{2}{c}{AB} & C \\\\ x & y & z \\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    QVERIFY(g.hasMultiSpan);
    QCOMPARE(g.rows, 2);
    QCOMPARE(g.cols, 3);
    QCOMPARE(g.cells.size(), 5);
    QCOMPARE(g.cells.at(0).colSpan, 2);
    QCOMPARE(g.cells.at(1).col, 2);
    QCOMPARE(toLatex(g), src);
}

void TestTableRoundtrip::multiRow() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{cc}\\multirow{2}{*}{X} & A \\\\ & B \\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    QVERIFY(g.hasMultiSpan);
    QCOMPARE(g.rows, 2);
    QCOMPARE(g.cols, 2);
    QCOMPARE(g.cells.at(0).rowSpan, 2);
    QCOMPARE(g.cells.at(1).raw, QStringLiteral(" A "));
    QCOMPARE(toLatex(g), src);
}

void TestTableRoundtrip::nestedTable() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{c}\\begin{tabular}{cc}a & b \\\\ c & d \\end{tabular} "
        "\\\\ Z \\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    QCOMPARE(g.rows, 2);
    QCOMPARE(g.cols, 1);
    QCOMPARE(g.cells.size(), 2);
    QVERIFY(g.cells.at(0).nested);
    QVERIFY(g.hasUnsupported);                    // 嵌套结构必须保留 raw
    QCOMPARE(toLatex(g), src);
}

void TestTableRoundtrip::booktabs() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{cc}\\toprule A & B \\\\ \\midrule C & D "
        "\\\\ \\bottomrule\\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    QVERIFY(g.hasBooktabs);
    QCOMPARE(g.rows, 2);
    QCOMPARE(toLatex(g), src);                    // booktabs 规则原样保留
}

void TestTableRoundtrip::replaceCellKeepsRaw() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{|c|c|}\n\\hline\nA & B \\\\\nC & D \\\\\n\\hline\n\\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());
    const TableCell& first = g.cells.at(0);
    const QString expected = src.left(first.sourceRange[0])
                           + QStringLiteral("X")
                           + src.mid(first.sourceRange[1]);

    const TableGrid changed = replaceCell(g, 0, 0, QStringLiteral("X"));
    QCOMPARE(toLatex(changed), expected);
    QCOMPARE(toLatex(g), src);                    // 原 grid 未被改动
    QCOMPARE(changed.cells.at(1).raw, g.cells.at(1).raw); // 其余单元格逐字节保留
}

void TestTableRoundtrip::structuralEdits() {
    const QString src = QStringLiteral(
        "\\begin{tabular}{cc}A & B \\\\ C & D \\end{tabular}");
    const TableGrid g = parse(src, 0, src.size());

    const TableGrid merged = mergeCells(g, 0, 0, 1, 2);
    QVERIFY(merged.hasMultiSpan);
    QCOMPARE(merged.cells.size(), 3);
    QCOMPARE(merged.cells.at(0).colSpan, 2);
    QVERIFY(toLatex(merged).contains(QStringLiteral("\\multicolumn{2}{c}{A }")));
    QCOMPARE(merged.cells.at(1).raw, QStringLiteral("C ")); // 未涉及的单元格保留

    const TableGrid split = splitCells(merged, 0, 0);
    QCOMPARE(split.cells.size(), 4);
    QCOMPARE(split.cells.at(0).colSpan, 1);
    QVERIFY(!toLatex(split).contains(QStringLiteral("\\multicolumn")));

    QCOMPARE(addRow(split).rows, 3);
    QCOMPARE(addColumn(split).cols, 3);
    QCOMPARE(removeRow(split, 1).rows, 1);
    QCOMPARE(removeColumn(split, 1).cols, 1);
}

void TestTableRoundtrip::unsupportedRawEscape() {
    const QString src = QStringLiteral("not a table");
    const TableGrid g = parse(src, 0, src.size());

    QVERIFY(g.hasUnsupported);
    QVERIFY(g.cells.isEmpty());
    QCOMPARE(toLatex(g), src);                    // 逃生通道：整体原文保留
}

QTEST_GUILESS_MAIN(TestTableRoundtrip)
#include "test_table_roundtrip.moc"
