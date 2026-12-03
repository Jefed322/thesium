#include <QtTest>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QRect>
#include <QSignalSpy>
#include <QTextCursor>

#include "AstNode.h"
#include "DocumentModel.h"
#include "NodeEditor.h"
#include "VisualEditor.h"
#include "NodeEditDialog.h"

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

int findViewPos(const VisualEditor& editor, const QString& nodeId) {
    const int count = editor.document()->characterCount() - 1;
    for (int i = 0; i < count; ++i) {
        if (editor.nodeIdAtViewPos(i) == nodeId) return i;
    }
    return -1;
}

} // namespace

class TestV2Gui : public QObject {
    Q_OBJECT

private slots:
    void doubleClickOpensEditorAndCommits();
    void opaqueDoubleClickOpensRawEditor();
    void viewCursorMapsAcrossObjects();
    void inlineTypingWithProtectedObjects();
    void inlineTypingAtDocumentEnd();
    void imeCommitWritesBack();
    void cursorNodeHintEmitted();
};

void TestV2Gui::doubleClickOpensEditorAndCommits() {
    const QString src = QStringLiteral("\\section{绪论}\n正文 \\textbf{重点}。\n");
    DocumentModel doc(src);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int viewPos = findViewPos(editor, heading->id);
    QVERIFY(viewPos >= 0);
    QVERIFY(editor.viewCursorToSource() >= 0);

    QSignalSpy spy(&editor, &VisualEditor::editRequested);
    QTextCursor c(editor.document());
    c.setPosition(viewPos);
    QTest::mouseDClick(editor.viewport(), Qt::LeftButton, Qt::NoModifier,
                       editor.cursorRect(c).center());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), heading->id);

    const AstNode* node = doc.sourceMap().nodeById(heading->id);
    const NodeCapability cap = NodeEditor::capability(node, doc.source());
    NodeEditDialog dialog(node, cap, doc.source());
    QPlainTextEdit* textEdit = dialog.findChild<QPlainTextEdit*>();
    QVERIFY(textEdit);
    textEdit->setPlainText(QStringLiteral("新绪论"));
    QComboBox* levelCombo = dialog.findChild<QComboBox*>();
    QVERIFY(levelCombo);
    levelCombo->setCurrentIndex(2);  // subsection

    const QVector<NodeEdit> edits = dialog.edits();
    QVERIFY(edits.size() >= 2);
    int cursor = -1;
    const QString updated = NodeEditor::applyEdits(doc.source(), edits, &cursor);
    QVERIFY(updated.contains(QStringLiteral("\\subsection{新绪论}")));
    QVERIFY(cursor >= 0);

    doc.replaceAll(updated, QStringLiteral("visual-node-edit"));
    QCOMPARE(doc.source(), updated);
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), src);
}

void TestV2Gui::opaqueDoubleClickOpensRawEditor() {
    // 用非导言区未知命令（导言区技术命令在类 Word 视图中按设计隐藏）
    const QString src = QStringLiteral("\\mystery{a,b}\n正文\n");
    DocumentModel doc(src);
    const AstNode* opaque = findNode(doc.ast().data(), NodeType::Opaque);
    QVERIFY(opaque);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int viewPos = findViewPos(editor, opaque->id);
    QVERIFY(viewPos >= 0);
    QSignalSpy editSpy(&editor, &VisualEditor::editRequested);
    QSignalSpy messageSpy(&editor, &VisualEditor::messageRequested);
    QTextCursor c(editor.document());
    c.setPosition(viewPos);
    QTest::mouseDClick(editor.viewport(), Qt::LeftButton, Qt::NoModifier,
                       editor.cursorRect(c).center());
    QCOMPARE(editSpy.count(), 1);
    QCOMPARE(editSpy.at(0).at(0).toString(), opaque->id);
    QCOMPARE(messageSpy.count(), 0);

    const AstNode* node = doc.sourceMap().nodeById(opaque->id);
    const NodeCapability cap = NodeEditor::capability(node, doc.source());
    QVERIFY(cap.rawEditable);
    NodeEditDialog dialog(node, cap, doc.source());
    QPlainTextEdit* rawEdit = dialog.findChild<QPlainTextEdit*>(
        QStringLiteral("rawLatexEdit"));
    QVERIFY(rawEdit);
    QCOMPARE(rawEdit->toPlainText(), QStringLiteral("\\mystery{a,b}"));

    rawEdit->setPlainText(QStringLiteral("\\noindent"));
    const QVector<NodeEdit> edits = dialog.edits();
    QCOMPARE(edits.size(), 1);
    QVERIFY(edits.at(0).ok);
    const QString updated = NodeEditor::applyEdits(doc.source(), edits);
    QCOMPARE(updated, QStringLiteral("\\noindent\n正文\n"));

    doc.replaceAll(updated, QStringLiteral("visual-edit-raw"));
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), src);
}

void TestV2Gui::viewCursorMapsAcrossObjects() {
    const QString src = QStringLiteral("前 \\cite{alpha} 后 \\textbf{重点}。\n");
    DocumentModel doc(src);
    const AstNode* cite = findNode(doc.ast().data(), NodeType::Cite);
    QVERIFY(cite);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int viewPos = findViewPos(editor, cite->id);
    QVERIFY(viewPos >= 0);
    QCOMPARE(editor.nodeIdAtViewPos(viewPos), cite->id);
    QTextCursor c(editor.document());
    c.setPosition(viewPos);
    editor.setTextCursor(c);
    const int srcPos = editor.viewCursorToSource();
    QVERIFY(srcPos >= cite->start && srcPos < cite->end);
}

void TestV2Gui::inlineTypingWithProtectedObjects() {
    // 文档中存在受保护对象时，普通文本处打字必须能写回源码。
    const QString src = QStringLiteral("开头 \\cite{alpha} 结尾。\n");
    DocumentModel doc(src);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("结尾"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx + 2);   // 「结尾」两字之后
    editor.setTextCursor(c);

    const QString before = doc.source();
    QSignalSpy msgSpy(&editor, &VisualEditor::messageRequested);
    QTest::keyClicks(&editor, QStringLiteral("X"));
    QVERIFY2(doc.source() != before,
             qPrintable(QStringLiteral("打字未写回源码，源码仍为：%1").arg(doc.source())));
    QVERIFY2(doc.source().contains(QStringLiteral("结尾X")),
             qPrintable(QStringLiteral("实际源码：%1").arg(doc.source())));
    QCOMPARE(msgSpy.count(), 0);
}

void TestV2Gui::inlineTypingAtDocumentEnd() {
    const QString src = QStringLiteral("第一段。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    QTextCursor c(editor.document());
    c.movePosition(QTextCursor::End);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);
    QSignalSpy msgSpy(&editor, &VisualEditor::messageRequested);
    QTest::keyClicks(&editor, QStringLiteral("X"));
    QVERIFY2(doc.source().contains(QStringLiteral("X")),
             qPrintable(QStringLiteral("实际源码：%1").arg(doc.source())));
    QCOMPARE(msgSpy.count(), 0);
}

void TestV2Gui::imeCommitWritesBack() {
    const QString src = QStringLiteral("正文 \\cite{alpha} 结束。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("结束"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx + 2);
    editor.setTextCursor(c);

    QInputMethodEvent preedit(QStringLiteral("shi"), {});
    QCoreApplication::sendEvent(&editor, &preedit);
    QInputMethodEvent commit;
    commit.setCommitString(QStringLiteral("实"));
    QCoreApplication::sendEvent(&editor, &commit);

    QVERIFY2(doc.source().contains(QStringLiteral("结束实")),
             qPrintable(QStringLiteral("实际源码：%1").arg(doc.source())));
}

void TestV2Gui::cursorNodeHintEmitted() {
    const QString src = QStringLiteral("\\section{绪论}\n正文。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(heading);
    const int viewPos = findViewPos(editor, heading->id);
    QVERIFY(viewPos >= 0);

    QSignalSpy spy(&editor, &VisualEditor::cursorNodeChanged);
    QTextCursor c(editor.document());
    c.setPosition(viewPos);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::keyClick(&editor, Qt::Key_Right);
    QVERIFY(spy.count() >= 1);
    QCOMPARE(spy.last().at(0).toString(), heading->id);
}

QTEST_MAIN(TestV2Gui)
#include "test_v2_gui.moc"
