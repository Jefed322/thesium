// 排版模式交互回归：段落对齐、Office 快捷键、模式名称。
#include <QtTest>
#include <QSignalSpy>
#include <QTextBlock>
#include <QTextCursor>

#include "DocumentModel.h"
#include "VisualEditor.h"

using namespace paper;

namespace {

void showEditor(VisualEditor& editor, DocumentModel& doc) {
    editor.setModel(&doc);
    editor.resize(700, 700);
    editor.show();
    QTest::qWait(40);
}

QTextBlock blockAtViewPos(VisualEditor& editor, int pos) {
    QTextCursor c(editor.document());
    c.setPosition(qBound(0, pos, editor.document()->characterCount() - 1));
    return c.block();
}

} // namespace

class TestVisualActions : public QObject {
    Q_OBJECT

private slots:
    void centerWrapsParagraphAndRendersCentered();
    void centerToggleOffRestoresLeftAlignment();
    void centerShortcutWorksWithoutRibbon();
    void boldShortcutWrapsSelection();
    void undoShortcutKeepsSourceAndViewConsistent();
};

void TestVisualActions::centerWrapsParagraphAndRendersCentered() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int pos = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos >= 0);
    QTextCursor c(editor.document());
    c.setPosition(pos + 1);  // 段落内部，无选区
    editor.setTextCursor(c);

    editor.applyFormat(VisualEditor::FormatKind::AlignCenter);
    QTest::qWait(20);

    QVERIFY2(doc.source().contains(QStringLiteral("\\begin{center}")),
             qPrintable(doc.source()));
    QVERIFY2(doc.source().contains(QStringLiteral("中文正文测试。")),
             qPrintable(doc.source()));

    const QTextBlock block = blockAtViewPos(editor, pos);
    QVERIFY(block.isValid());
    QVERIFY2(block.blockFormat().alignment() & Qt::AlignHCenter,
             qPrintable(QStringLiteral("src=%1 plain=%2 block=%3 pos=%4 align=%5")
                            .arg(doc.source(), editor.toPlainText(), block.text())
                            .arg(block.position())
                            .arg(int(block.blockFormat().alignment()))));
}

void TestVisualActions::centerToggleOffRestoresLeftAlignment() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int pos = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos >= 0);
    QTextCursor c(editor.document());
    c.setPosition(pos + 1);
    editor.setTextCursor(c);

    editor.applyFormat(VisualEditor::FormatKind::AlignCenter);
    QTest::qWait(20);
    QVERIFY(doc.source().contains(QStringLiteral("\\begin{center}")));

    // 再点一次「居中」应脱掉 center 外壳，并恢复左对齐视觉。
    const int pos2 = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos2 >= 0);
    QTextCursor c2(editor.document());
    c2.setPosition(pos2 + 1);
    editor.setTextCursor(c2);
    editor.applyFormat(VisualEditor::FormatKind::AlignCenter);
    QTest::qWait(20);

    QVERIFY2(!doc.source().contains(QStringLiteral("\\begin{center}")),
             qPrintable(doc.source()));
    const QTextBlock block = blockAtViewPos(editor, pos2);
    QVERIFY(block.isValid());
    QVERIFY2(!(block.blockFormat().alignment() & Qt::AlignHCenter),
             qPrintable(QString::number(int(block.blockFormat().alignment()))));
}

void TestVisualActions::centerShortcutWorksWithoutRibbon() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int pos = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos >= 0);
    QTextCursor c(editor.document());
    c.setPosition(pos);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QTest::keyClick(&editor, Qt::Key_E, Qt::ControlModifier);
    QTest::qWait(20);
    QVERIFY2(doc.source().contains(QStringLiteral("\\begin{center}")),
             qPrintable(doc.source()));
}

void TestVisualActions::boldShortcutWrapsSelection() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);

    const int pos = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos >= 0);
    QTextCursor c(editor.document());
    c.setPosition(pos);
    c.setPosition(pos + 2, QTextCursor::KeepAnchor);
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    int sp = -1;
    int sl = -1;
    QVERIFY(editor.viewSelectionToSource(&sp, &sl));
    QCOMPARE(sl, 2);

    QTest::keyClick(&editor, Qt::Key_B, Qt::ControlModifier);
    QTest::qWait(20);
    QVERIFY2(doc.source().contains(QStringLiteral("\\textbf{正文}")),
             qPrintable(doc.source()));
}

void TestVisualActions::undoShortcutKeepsSourceAndViewConsistent() {
    const QString src = QStringLiteral("\\section{绪论}\n中文正文测试。\n");
    DocumentModel doc(src);
    VisualEditor editor;
    showEditor(editor, doc);
    connect(&editor, &VisualEditor::undoRequested, &editor, [&]() {
        if (doc.undo()) editor.renderProjection();
    });
    connect(&editor, &VisualEditor::redoRequested, &editor, [&]() {
        if (doc.redo()) editor.renderProjection();
    });

    const int pos = editor.toPlainText().indexOf(QStringLiteral("正文"));
    QVERIFY(pos >= 0);
    QTextCursor c(editor.document());
    c.setPosition(pos + 2);  // “正文”之后
    editor.setTextCursor(c);
    editor.setFocus();
    QTest::qWait(10);

    QTest::keyClicks(&editor, QStringLiteral("X"));
    QTest::qWait(30);
    QVERIFY2(doc.source().contains(QStringLiteral("中文正文X测试")), qPrintable(doc.source()));

    QTest::keyClick(&editor, Qt::Key_Z, Qt::ControlModifier);
    QTest::qWait(40);
    QVERIFY2(!doc.source().contains(QStringLiteral("中文正文X测试")), qPrintable(doc.source()));
    QVERIFY2(editor.toPlainText().contains(QStringLiteral("中文正文测试")),
             qPrintable(editor.toPlainText()));
}

QTEST_MAIN(TestVisualActions)
#include "test_visual_actions.moc"
