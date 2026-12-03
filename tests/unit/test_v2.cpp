#include <QtTest>

#include "AstNode.h"
#include "DocumentModel.h"
#include "NodeEditor.h"

using namespace paper;

namespace {

const AstNode* findNode(const AstNode* node, NodeType type) {
    if (!node) return nullptr;
    if (node->type == type) return node;
    for (const AstNode::Ptr& child : node->children) {
        if (const AstNode* found = findNode(child.data(), type)) return found;
    }
    return nullptr;
}

} // namespace

class TestV2 : public QObject {
    Q_OBJECT

private slots:
    void capability_heading_and_text();
    void replace_text_preserves_shell_and_escapes();
    void set_level_rewrites_command();
    void set_emphasis_style();
    void set_env_renames_both_tags();
    void set_cite_keys();
    void opaque_raw_editable();
    void opaque_raw_replace_rejects_invalid();
    void node_by_id_and_undo();
    void apply_edits_skips_overlap();
    void insert_after_node();
};

void TestV2::capability_heading_and_text() {
    const QString src = QStringLiteral("\\section{绪论}\n正文 \\textbf{重点}。\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);

    const NodeCapability cap = NodeEditor::capability(heading, src);
    QVERIFY(cap.textEditable);
    QVERIFY(cap.propertiesEditable);
    QCOMPARE(cap.kind, NodeEditKind::Heading);
    QCOMPARE(cap.text, QStringLiteral("绪论"));
    QCOMPARE(cap.cmd, QStringLiteral("section"));
    QCOMPARE(cap.level, 2);
    QVERIFY(cap.properties.contains(QStringLiteral("level")));

    const AstNode* text = findNode(doc.ast().data(), NodeType::Text);
    QVERIFY(text);
    const NodeCapability textCap = NodeEditor::capability(text, src);
    QVERIFY(textCap.textEditable);
    QCOMPARE(textCap.kind, NodeEditKind::Text);
}

void TestV2::replace_text_preserves_shell_and_escapes() {
    const QString src = QStringLiteral("\\section{绪论}\n正文。\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);

    const NodeEdit edit = NodeEditor::replaceText(
        src, heading, QStringLiteral("新标题}含花括号"));
    QVERIFY(edit.ok);
    const QString updated = NodeEditor::applyEdits(src, {edit});
    QCOMPARE(updated,
             QStringLiteral("\\section{新标题\\}含花括号}\n正文。\n"));

    // 命令外壳逐字节保留
    QVERIFY(updated.startsWith(QStringLiteral("\\section{")));
    QVERIFY(updated.endsWith(QStringLiteral("}\n正文。\n")));
}

void TestV2::set_level_rewrites_command() {
    const QString src = QStringLiteral("\\section{方法}\n内容\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);

    const QVector<NodeEdit> edits =
        NodeEditor::setProperty(src, heading, QStringLiteral("level"), 3);
    QCOMPARE(edits.size(), 1);
    const QString updated = NodeEditor::applyEdits(src, edits);
    QCOMPARE(updated, QStringLiteral("\\subsection{方法}\n内容\n"));
}

void TestV2::set_emphasis_style() {
    const QString src = QStringLiteral("这是 \\textbf{重点} 内容。\n");
    DocumentModel doc(src);
    const AstNode* emph = findNode(doc.ast().data(), NodeType::Emphasis);
    QVERIFY(emph);

    const QVector<NodeEdit> edits =
        NodeEditor::setProperty(src, emph, QStringLiteral("cmd"),
                                QStringLiteral("emph"));
    QCOMPARE(edits.size(), 1);
    const QString updated = NodeEditor::applyEdits(src, edits);
    QCOMPARE(updated, QStringLiteral("这是 \\emph{重点} 内容。\n"));
}

void TestV2::set_env_renames_both_tags() {
    const QString src = QStringLiteral("\\begin{itemize}\n\\item 一\n\\end{itemize}\n");
    DocumentModel doc(src);
    const AstNode* env = findNode(doc.ast().data(), NodeType::Environment);
    QVERIFY(env);

    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        src, env, QStringLiteral("env"), QStringLiteral("enumerate"));
    QCOMPARE(edits.size(), 2);
    const QString updated = NodeEditor::applyEdits(src, edits);
    QCOMPARE(updated,
             QStringLiteral("\\begin{enumerate}\n\\item 一\n\\end{enumerate}\n"));
    QVERIFY(!updated.contains(QStringLiteral("itemize")));
}

void TestV2::set_cite_keys() {
    const QString src = QStringLiteral("见 \\cite{zhang2023,nature2020}。\n");
    DocumentModel doc(src);
    const AstNode* cite = findNode(doc.ast().data(), NodeType::Cite);
    QVERIFY(cite);

    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        src, cite, QStringLiteral("keys"), QStringList{QStringLiteral("alpha"),
                                                       QStringLiteral("beta")});
    QCOMPARE(edits.size(), 1);
    const QString updated = NodeEditor::applyEdits(src, edits);
    QCOMPARE(updated, QStringLiteral("见 \\cite{alpha,beta}。\n"));
}

void TestV2::opaque_raw_editable() {
    const QString src = QStringLiteral("\\mystery{a,b}\n正文\n");
    DocumentModel doc(src);
    const AstNode* opaque = findNode(doc.ast().data(), NodeType::Opaque);
    QVERIFY(opaque);

    const NodeCapability cap = NodeEditor::capability(opaque, src);
    QVERIFY(cap.rawEditable);
    QCOMPARE(cap.rawText, QStringLiteral("\\mystery{a,b}"));
    QCOMPARE(cap.rawStart, opaque->start);
    QCOMPARE(cap.rawEnd, opaque->end);
    // 普通文本替换仍被拒绝，避免把原始 LaTeX 当作正文转义。
    const NodeEdit textEdit = NodeEditor::replaceText(src, opaque, QStringLiteral("x"));
    QVERIFY(!textEdit.ok);

    const NodeEdit edit =
        NodeEditor::replaceRaw(src, opaque, QStringLiteral("\\noindent"));
    QVERIFY(edit.ok);
    QCOMPARE(edit.removed, opaque->end - opaque->start);
    const QString updated = NodeEditor::applyEdits(src, {edit});
    QCOMPARE(updated, QStringLiteral("\\noindent\n正文\n"));

    doc.replaceAll(updated, QStringLiteral("visual-edit-raw"));
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), src);
    QVERIFY(doc.redo());
    QCOMPARE(doc.source(), updated);
}

void TestV2::opaque_raw_replace_rejects_invalid() {
    const QString src = QStringLiteral("\\mystery{a}\n正文\n");
    DocumentModel doc(src);
    const AstNode* opaque = findNode(doc.ast().data(), NodeType::Opaque);
    QVERIFY(opaque);

    QVERIFY(!NodeEditor::replaceRaw(src, opaque, QString()).ok);
    QVERIFY(!NodeEditor::replaceRaw(src, opaque, QStringLiteral("\\textbf{未闭合")).ok);
    QVERIFY(!NodeEditor::replaceRaw(src, opaque,
                                    QStringLiteral("\\begin{document}\\end{document}")).ok);

    // Verbatim 按原文逐字节保留，即使包含不成对的大括号也不做语法假设。
    const QString verbatimSrc =
        QStringLiteral("\\begin{verbatim}\nif (x) {\n\\end{verbatim}\n");
    DocumentModel verbatimDoc(verbatimSrc);
    const AstNode* verbatim = findNode(verbatimDoc.ast().data(), NodeType::Verbatim);
    QVERIFY(verbatim);
    NodeEdit e = NodeEditor::replaceRaw(verbatimSrc, verbatim,
                                        QStringLiteral("\\begin{verbatim}\n}\n\\end{verbatim}"));
    QVERIFY(e.ok);
    QCOMPARE(NodeEditor::applyEdits(verbatimSrc, {e}),
             QStringLiteral("\\begin{verbatim}\n}\n\\end{verbatim}\n"));
}

void TestV2::node_by_id_and_undo() {
    const QString src = QStringLiteral("\\section{原始}\n正文\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);
    QVERIFY(doc.sourceMap().nodeById(heading->id));
    QCOMPARE(doc.sourceMap().nodeById(heading->id)->type, NodeType::Heading);

    const NodeEdit edit =
        NodeEditor::replaceText(src, heading, QStringLiteral("修改"));
    const QString updated = NodeEditor::applyEdits(src, {edit});
    doc.replaceAll(updated, QStringLiteral("visual-node-edit"));
    QCOMPARE(doc.source(), updated);
    QVERIFY(doc.isDirty());
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), src);
    QVERIFY(doc.redo());
    QCOMPARE(doc.source(), updated);
}

void TestV2::apply_edits_skips_overlap() {
    const QString src = QStringLiteral("abcdef");
    NodeEdit first;
    first.ok = true;
    first.pos = 1;
    first.removed = 3;
    first.inserted = QStringLiteral("X");
    NodeEdit overlap;
    overlap.ok = true;
    overlap.pos = 2;
    overlap.removed = 2;
    overlap.inserted = QStringLiteral("Y");
    QCOMPARE(NodeEditor::applyEdits(src, {first, overlap}), QStringLiteral("aXef"));
}

void TestV2::insert_after_node() {
    const QString src = QStringLiteral("\\section{一}\n正文\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);

    // 源在 heading 后已有换行，插入片段只需前置换行、不重复末尾换行
    const NodeEdit edit = NodeEditor::insertAfter(
        src, heading, QStringLiteral("\n\\section{二}"));
    QVERIFY(edit.ok);
    const QString updated = NodeEditor::applyEdits(src, {edit});
    QCOMPARE(updated,
             QStringLiteral("\\section{一}\n\\section{二}\n正文\n"));

    DocumentModel reparsed(updated);
    const AstNode* first = findNode(reparsed.ast().data(), NodeType::Heading);
    QVERIFY(first);
    QCOMPARE(updated.count(QStringLiteral("\\section{")), 2);
    QCOMPARE(reparsed.sourceMap().projection().viewText.count(QStringLiteral("一")), 1);
}

QTEST_MAIN(TestV2)
#include "test_v2.moc"
