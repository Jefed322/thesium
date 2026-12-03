#include <QtTest>

#include "AstNode.h"
#include "IncrementalParser.h"
#include "StructureCommands.h"
#include "StructureConverter.h"

using namespace paper;

class TestStructure : public QObject {
    Q_OBJECT

private slots:
    void losslessRoundtrip();
    void roleMapping();
    void stableIds();
    void opaqueRejected();
    void headingEdit();
    void figureWidthEdit();
    void tableSpecEdit();
    void citeKeysEdit();
    void textEditEscapesBrace();
};

void TestStructure::losslessRoundtrip() {
    const QString src = QStringLiteral(
        "\\documentclass{article}\n"
        "\\section{引言}\n"
        "正文 \\textbf{加粗} 与 $x^2$ 和 \\cite{key2020}。\n"
        "\\begin{itemize}\n\\item 一\n\\item 二\n\\end{itemize}\n"
        "\\begin{tabular}{cc}a & b \\\\ c & d\\end{tabular}\n"
        "\\begin{tikzpicture}\\draw (0,0)--(1,1);\\end{tikzpicture}\n"
        "\\unknowncmd{opaque}\\end{document}\n");

    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    QCOMPARE(tree.toSource(src), src);          // 核心不变量：逐字节无损
    QVERIFY(tree.root);
    QCOMPARE(tree.root->sourceStart, 0);
    QCOMPARE(tree.root->sourceEnd, src.size());
    QVERIFY(!tree.source.isEmpty());
}

void TestStructure::roleMapping() {
    const QString src = QStringLiteral(
        "\\section{S}\nText \\cite{k} \\ref{l} $x$ \\[y\\]\n"
        "\\includegraphics[width=0.5\\textwidth]{fig.png}\n"
        "\\begin{tabular}{c}a\\end{tabular}\n% comment\n");
    IncrementalParser parser;
    const StructureTree tree = StructureConverter::fromAst(parser.parseFull(src), src);

    QVERIFY(!tree.headings().isEmpty());
    QCOMPARE(tree.headings().at(0)->role, StructureRole::Heading);
    QCOMPARE(tree.nodesWithRole(StructureRole::Citation).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::Reference).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::MathInline).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::MathDisplay).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::Figure).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::Table).size(), 1);
    QCOMPARE(tree.nodesWithRole(StructureRole::RawInline).size(), 1); // 注释
}

void TestStructure::stableIds() {
    const QString src = QStringLiteral("\\section{A}\nText\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    QVERIFY(!tree.headings().isEmpty());
    const QString id = tree.headings().at(0)->id;
    QVERIFY(!id.isEmpty());
    QVERIFY(tree.nodeById(id) != nullptr);

    const QString src2 = QStringLiteral("\\section{A}\nText more\n");
    const AstNode::Ptr ast2 = parser.parseIncremental(src2, ast, 18, 0, 5);
    const StructureTree tree2 = StructureConverter::fromAst(ast2, src2);
    QVERIFY(!tree2.headings().isEmpty());
    QCOMPARE(tree2.headings().at(0)->id, id);
}

void TestStructure::opaqueRejected() {
    const QString src = QStringLiteral("\\begin{tikzpicture}\\draw(0,0);\\end{tikzpicture}\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const QVector<StructureNode*> raws = tree.nodesWithRole(StructureRole::RawBlock);
    QVERIFY(!raws.isEmpty());
    QVERIFY(raws.at(0)->opaque);

    const StructureEdit edit = StructureCommands::replaceText(
        src, tree, ast.data(), raws.at(0)->id, QStringLiteral("hacked"));
    QVERIFY(!edit.ok);
    QVERIFY(!edit.error.isEmpty());
}

void TestStructure::headingEdit() {
    const QString src = QStringLiteral("\\section{Old}\nBody\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const StructureEdit edit = StructureCommands::setHeadingLevel(
        src, tree, ast.data(), tree.headings().at(0)->id, 2);
    QVERIFY(edit.ok);
    QVERIFY(edit.changed);
    QVERIFY(edit.newSource.contains(QStringLiteral("\\subsection{Old}")));
    QCOMPARE(tree.toSource(src), src); // 编辑不污染原树的不变量
}

void TestStructure::figureWidthEdit() {
    const QString src = QStringLiteral("\\includegraphics[width=0.5\\textwidth]{fig.png}\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const StructureNode* fig = tree.nodesWithRole(StructureRole::Figure).at(0);
    const StructureEdit edit = StructureCommands::setImageWidth(
        src, tree, ast.data(), fig->id, QStringLiteral("0.8\\textwidth"));
    QVERIFY(edit.ok);
    QVERIFY(edit.newSource.contains(QStringLiteral("width=0.8\\textwidth")));
}

void TestStructure::tableSpecEdit() {
    const QString src = QStringLiteral("\\begin{tabular}{cc}a & b\\end{tabular}\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const StructureNode* tbl = tree.nodesWithRole(StructureRole::Table).at(0);
    const StructureEdit edit = StructureCommands::setTableColSpec(
        src, tree, ast.data(), tbl->id, QStringLiteral("ccc"));
    QVERIFY(edit.ok);
    QVERIFY(edit.newSource.contains(QStringLiteral("{ccc}")));
}

void TestStructure::citeKeysEdit() {
    const QString src = QStringLiteral("See \\cite{old2020}.\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const StructureNode* cite = tree.nodesWithRole(StructureRole::Citation).at(0);
    const StructureEdit edit = StructureCommands::setCiteKeys(
        src, tree, ast.data(), cite->id, QStringList{QStringLiteral("new2024"),
                                                     QStringLiteral("new2025")});
    QVERIFY(edit.ok);
    QVERIFY(edit.newSource.contains(QStringLiteral("new2024,new2025")));
}

void TestStructure::textEditEscapesBrace() {
    const QString src = QStringLiteral("\\section{Title}\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    const StructureEdit edit = StructureCommands::replaceText(
        src, tree, ast.data(), tree.headings().at(0)->id, QStringLiteral("A} B"));
    QVERIFY(edit.ok);
    QVERIFY(edit.newSource.contains(QStringLiteral("A\\} B")));
}

QTEST_MAIN(TestStructure)
#include "test_structure.moc"
