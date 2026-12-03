#include <QtTest>
#include <QApplication>
#include <QTextCursor>

#include "DocumentModel.h"
#include "VisualEditor.h"
#include "PaperPageWidget.h"

class TestPaperPageGui : public QObject {
    Q_OBJECT

private slots:
    void paperWrappingKeepsMappingAndEditing();
};

void TestPaperPageGui::paperWrappingKeepsMappingAndEditing() {
    paper::DocumentModel model;
    model.replaceAll(QStringLiteral("\\section{绪论}\n"
                                    "这是正文。\n"
                                    "引用 \\cite{key2020} 与表格。\n"),
                     QStringLiteral("init"));
    auto* editor = new paper::VisualEditor;
    editor->setModel(&model);
    paper::PaperPageWidget page;
    page.setEditor(editor);
    QCOMPARE(editor->document()->documentMargin(), 96);

    editor->renderProjection();
    QApplication::processEvents();

    // 纸张包装只改容器，视图→源码映射仍有效。
    const int src = editor->viewCursorToSource();
    QVERIFY(src >= 0 && src <= model.source().size());

    // 受保护芯片仍以对象替换字符存在（citation 文本被折叠为芯片）。
    QVERIFY(editor->toPlainText().contains(QChar(QChar::ObjectReplacementCharacter)));

    QTextCursor cursor(editor->document());
    cursor.movePosition(QTextCursor::Start);
    cursor.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
    editor->setTextCursor(cursor);
    editor->applyFormat(paper::VisualEditor::FormatKind::Bold);
    QVERIFY(model.source().contains(QStringLiteral("\\textbf")));

    page.setRulerVisible(true);
    QVERIFY(page.rulerVisible());
    page.setContentMargin(48);
    QCOMPARE(editor->document()->documentMargin(), 48);
    page.setContentMargin(qRound(2.54 * 38));
    QCOMPARE(editor->document()->documentMargin(), qRound(2.54 * 38));
    page.setRulerVisible(false);
    QVERIFY(!page.rulerVisible());
}

QTEST_MAIN(TestPaperPageGui)
#include "test_paper_page_gui.moc"
