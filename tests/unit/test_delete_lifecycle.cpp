#include <QtTest>
#include <QSignalSpy>
#include <QTextCursor>

#include "AstNode.h"
#include "DocumentModel.h"
#include "NodeEditor.h"
#include "VisualEditor.h"

using namespace paper;

namespace {

const AstNode* findNodeByType(const AstNode* node, NodeType type) {
    if (!node) return nullptr;
    if (node->type == type) return node;
    for (const AstNode::Ptr& child : node->children) {
        if (const AstNode* found = findNodeByType(child.data(), type)) return found;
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

void showEditor(VisualEditor& editor, DocumentModel& doc) {
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);
}

} // namespace

class TestDeleteLifecycle : public QObject {
    Q_OBJECT

private slots:
    void del01_singleCharacterBackspaceDeletes();
    void del02_rangeDeletionRemovesAll();
    void del03_crossChipSelectionRejected();
    void del04_deleteNearEndWithChip();
    void del05_hiddenEnvironmentShellPreserved();
    void del06_endInsertionBeforeDocumentEnd();
    void del07_emptyCiteKeysRejected();
    void rep01_singleReplaceMatchesReplaceAll();
};

void TestDeleteLifecycle::del01_singleCharacterBackspaceDeletes() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("测试"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx + 1);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QSignalSpy msgSpy(&editor, &VisualEditor::messageRequested);
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(doc.source(), QStringLiteral("\\section{绪论}\n中文正文试。\n"));
    QCOMPARE(msgSpy.count(), 0);
}

void TestDeleteLifecycle::del02_rangeDeletionRemovesAll() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("测试"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx);
    c.setPosition(idx + 2, QTextCursor::KeepAnchor);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(doc.source(), QStringLiteral("\\section{绪论}\n中文正文。\n"));
}

void TestDeleteLifecycle::del03_crossChipSelectionRejected() {
    const QString src = QStringLiteral("甲 \\cite{alpha} 乙。\n");
    DocumentModel doc(src);
    const AstNode* cite = findNodeByType(doc.ast().data(), NodeType::Cite);
    QVERIFY(cite);

    VisualEditor editor;
    showEditor(editor, doc);
    const int chip = findViewPos(editor, cite->id);
    QVERIFY2(chip > 0, qPrintable(QStringLiteral("未找到引用芯片：%1").arg(editor.toPlainText())));

    QTextCursor c(editor.document());
    c.setPosition(chip - 1);
    c.setPosition(chip + 2, QTextCursor::KeepAnchor);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QSignalSpy msgSpy(&editor, &VisualEditor::messageRequested);
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(doc.source(), src);
    QVERIFY(doc.source().contains(QStringLiteral("\\cite{alpha}")));
    QVERIFY2(msgSpy.count() > 0, qPrintable(QStringLiteral("跨芯片删除应提示使用专用编辑器")));
}

void TestDeleteLifecycle::del04_deleteNearEndWithChip() {
    const QString src = QStringLiteral("开头 \\cite{alpha} 尾巴。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int idx = editor.toPlainText().lastIndexOf(QStringLiteral("。"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx + 1);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    const QString before = doc.source();
    QTest::keyClick(&editor, Qt::Key_Backspace);
    QVERIFY2(doc.source() != before,
             qPrintable(QStringLiteral("文末删除被吞，源码仍为：%1").arg(doc.source())));
    QVERIFY(doc.source().contains(QStringLiteral("\\cite{alpha}")));
    QVERIFY(!doc.source().contains(QStringLiteral("尾巴。")));
}

void TestDeleteLifecycle::del05_hiddenEnvironmentShellPreserved() {
    const QString src = QStringLiteral("\\begin{center}\n居中\\end{center}\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("中"));
    QVERIFY2(idx >= 0, qPrintable(QStringLiteral("视图文本：%1").arg(editor.toPlainText())));
    QTextCursor c(editor.document());
    c.setPosition(idx + 1);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QTest::keyClick(&editor, Qt::Key_Backspace);
    QCOMPARE(doc.source(), QStringLiteral("\\begin{center}\n居\\end{center}\n"));
}

void TestDeleteLifecycle::del06_endInsertionBeforeDocumentEnd() {
    const QString src = QStringLiteral("\\documentclass{article}\n\\begin{document}\n正文。\n\\end{document}\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    QTextCursor c(editor.document());
    c.movePosition(QTextCursor::End);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QTest::keyClicks(&editor, QStringLiteral("X"));
    const int x = doc.source().indexOf(QLatin1Char('X'));
    const int endDoc = doc.source().indexOf(QStringLiteral("\\end{document}"));
    QVERIFY(x >= 0);
    QVERIFY(endDoc > 0);
    QVERIFY2(x < endDoc,
             qPrintable(QStringLiteral("文末输入落到了 document 结束之后：%1").arg(doc.source())));
}

void TestDeleteLifecycle::del07_emptyCiteKeysRejected() {
    const QString src = QStringLiteral("\\cite{alpha}");
    DocumentModel doc(src);
    const AstNode* cite = findNodeByType(doc.ast().data(), NodeType::Cite);
    QVERIFY(cite);

    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        doc.source(), cite, QStringLiteral("keys"), QStringList());
    QVERIFY(!edits.isEmpty());
    QVERIFY2(!edits.first().ok, qPrintable(QStringLiteral("清空 keys 应被拒绝")));
    QVERIFY2(!edits.first().error.isEmpty(), qPrintable(QStringLiteral("应给出删除引用引导")));

    const QString updated = NodeEditor::applyEdits(doc.source(), edits);
    QVERIFY(!updated.contains(QStringLiteral("\\cite{}")));
}

void TestDeleteLifecycle::rep01_singleReplaceMatchesReplaceAll() {
    const QString src = QStringLiteral("\\section{绪论}\n模型与模型。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int idx = editor.toPlainText().indexOf(QStringLiteral("模型"));
    QVERIFY(idx >= 0);
    QTextCursor c(editor.document());
    c.setPosition(idx);
    c.setPosition(idx + 2, QTextCursor::KeepAnchor);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);
    c.insertText(QStringLiteral("X"));
    editor.setTextCursor(c);

    QCOMPARE(doc.source(), QStringLiteral("\\section{绪论}\nX与模型。\n"));
}

QTEST_MAIN(TestDeleteLifecycle)
#include "test_delete_lifecycle.moc"
