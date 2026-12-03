#include <QtTest>
#include "AstNode.h"
#include "SourceMap.h"
#include "IncrementalParser.h"

using namespace paper;

class S1Test : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testNestedEnvironment();
    void testNewCommands();
    void testRoundtripNested();
    void testIncrementalReuse();
};

void S1Test::testNestedEnvironment() {
    // 同名嵌套 itemize：旧版 find 会在内层 \end 提前闭合
    const QString src = QStringLiteral(
        "\\section{实验}\n"
        "\\begin{itemize}\n"
        "  \\item 第一层 A\n"
        "  \\begin{itemize}\n"
        "    \\item 第二层 A1\n"
        "  \\end{itemize}\n"
        "  \\item 第一层 B\n"
        "\\end{itemize}\n"
        "正文。\n");
    IncrementalParser parser;
    auto root = parser.parseFull(src);
    QVector<AstNode::Ptr> envs;
    for (const auto& n : root->children) {
        if (n->type == NodeType::Environment) envs.append(n);
    }
    QCOMPARE(envs.size(), 1); // 外层 itemize 是顶层节点
    auto outer = envs.first();
    QCOMPARE(outer->meta.value(QStringLiteral("env")).toString(), QStringLiteral("itemize"));

    // 外层内部必须嵌套一个 itemize 环境节点
    int nested = 0;
    for (const auto& c : outer->children) {
        if (c->type == NodeType::Environment &&
            c->meta.value(QStringLiteral("env")).toString() == QStringLiteral("itemize")) {
            ++nested;
            // 子节点不得越出父区间
            QVERIFY(c->start >= outer->start && c->end <= outer->end);
        }
    }
    QCOMPARE(nested, 1);

    // 区间连续
    int cursor = 0;
    for (const auto& n : root->children) {
        QCOMPARE(n->start, cursor);
        cursor = n->end;
    }
    QCOMPARE(cursor, src.size());
}

void S1Test::testNewCommands() {
    const QString src = QStringLiteral(
        "\\begin{figure}[htbp]\n"
        "  \\caption[短]{长标题}\n"
        "  \\label{fig:a}\n"
        "\\end{figure}\n"
        "\\begin{itemize}\n"
        "  \\item[甲] 内容一\n"
        "\\end{itemize}\n");
    IncrementalParser parser;
    auto root = parser.parseFull(src);
    int caps = 0, items = 0;
    QVector<const AstNode*> stack{root.data()};
    while (!stack.isEmpty()) {
        const AstNode* n = stack.takeLast();
        if (n->type == NodeType::Caption) ++caps;
        if (n->type == NodeType::Item) ++items;
        for (const auto& c : n->children) stack.append(c.data());
    }
    QCOMPARE(caps, 1);
    QCOMPARE(items, 1);
}

void S1Test::testRoundtripNested() {
    const QString src = QStringLiteral(
        "\\begin{itemize}\n"
        "\\item A \\textbf{粗}\n"
        "\\begin{itemize}\n"
        "\\item B $x^2$\n"
        "\\end{itemize}\n"
        "\\item C \\cite{k2020}\n"
        "\\end{itemize}\n");
    IncrementalParser parser;
    auto ast = parser.parseFull(src);
    SourceMap map(src, ast);
    // 反复重建投影，源码不变（SourceMap 不修改 source，此处验证投影稳定）
    const auto p1 = map.rebuild();
    const auto p2 = map.rebuild();
    QCOMPARE(p1.viewText, p2.viewText);
    QCOMPARE(p1.viewToSource, p2.viewToSource);

    // 可见字符光标往返稳定
    for (int off : p1.viewToSource) {
        const int v = map.sourceCursorToView(off);
        QCOMPARE(map.viewCursorToSource(v), off);
    }
}

void S1Test::testIncrementalReuse() {
    const QString src = QStringLiteral(
        "\\section{背景}\n这是第一段。\n"
        "\\begin{itemize}\n\\item 列表项\n\\end{itemize}\n"
        "结尾段落。\n");
    IncrementalParser parser;
    auto ast = parser.parseFull(src);
    QSet<QString> before;
    for (const auto& n : ast->children) before.insert(n->id);

    // 在中部环境内部插入
    const int pos = src.indexOf(QStringLiteral("\\item")) + 5;
    QString edited = src;
    edited.insert(pos, QStringLiteral("插入"));
    auto newAst = parser.parseIncremental(edited, ast, pos, 0, 2);

    QSet<QString> after;
    for (const auto& n : newAst->children) after.insert(n->id);
    QVERIFY(!before.intersect(after).isEmpty());
    QCOMPARE(newAst->end, edited.size());
}

QTEST_MAIN(S1Test)
#include "test_s1.moc"
