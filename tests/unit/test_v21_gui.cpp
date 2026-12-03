#include <QtTest>
#include <QApplication>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QTextCursor>

#include "AstNode.h"
#include "DocumentModel.h"
#include "VisualEditor.h"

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

// QTest::mouseMove 在无交互桌面会话中不会投递 MouseMove；直接投递同样的事件。
void sendHover(VisualEditor& editor, int viewPos) {
    QTextCursor c(editor.document());
    c.setPosition(viewPos);
    const QPoint point = editor.cursorRect(c).center();
    const QPointF pos(point);
    QMouseEvent event(QEvent::MouseMove, pos, pos, pos,
                      Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(editor.viewport(), &event);
}

} // namespace

class TestV21Gui : public QObject {
    Q_OBJECT

private slots:
    void hoverCitationEmitsSourceOffset();
    void leavingCitationHidesCard();
};

void TestV21Gui::hoverCitationEmitsSourceOffset() {
    const QString src = QStringLiteral("前 \\cite{alpha,beta} 后 \\section{绪论}\n");
    DocumentModel doc(src);
    const AstNode* cite = findNode(doc.ast().data(), NodeType::Cite);
    QVERIFY(cite);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int viewPos = findViewPos(editor, cite->id);
    QVERIFY(viewPos >= 0);

    QSignalSpy spy(&editor, &VisualEditor::citationHover);
    sendHover(editor, viewPos);
    QVERIFY(spy.count() >= 1);
    const int offset = spy.at(0).at(0).toInt();
    QVERIFY(offset >= cite->start && offset < cite->end);
    QVERIFY(!spy.at(0).at(1).toPoint().isNull());
}

void TestV21Gui::leavingCitationHidesCard() {
    const QString src = QStringLiteral("前 \\cite{alpha} 后 \\section{绪论}\n");
    DocumentModel doc(src);
    const AstNode* cite = findNode(doc.ast().data(), NodeType::Cite);
    const AstNode* heading = findNode(doc.ast().data(), NodeType::Heading);
    QVERIFY(cite && heading);

    VisualEditor editor;
    editor.setModel(&doc);
    editor.show();
    QTest::qWait(30);

    const int citeView = findViewPos(editor, cite->id);
    const int headView = findViewPos(editor, heading->id);
    QVERIFY(citeView >= 0 && headView >= 0);

    QSignalSpy endSpy(&editor, &VisualEditor::citationHoverEnd);
    sendHover(editor, citeView);
    QCOMPARE(endSpy.count(), 0);

    sendHover(editor, headView);
    QVERIFY(endSpy.count() >= 1);
}

QTEST_MAIN(TestV21Gui)
#include "test_v21_gui.moc"
