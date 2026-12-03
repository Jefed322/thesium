#include <QtTest/QtTest>

#include "DocumentModel.h"
#include "EditorCommands.h"

using namespace paper;

class TestEditorCommands : public QObject {
    Q_OBJECT

private slots:
    void insertAndUndoIsSingleStep();
    void insertDeleteRoundtripKeepsSource();
    void viewInsertUsesViewCoordinates();
};

void TestEditorCommands::insertAndUndoIsSingleStep() {
    DocumentModel model(QStringLiteral("原文。"));
    EditorCommands commands(&model, &model.commands());
    QVERIFY(commands.insertSymbol(QStringLiteral("α"), 1));
    QVERIFY(model.source().contains(QStringLiteral("α")));
    QVERIFY(model.commands().canUndo());
    QVERIFY(model.undo());
    QCOMPARE(model.source(), QStringLiteral("原文。"));
}

void TestEditorCommands::insertDeleteRoundtripKeepsSource() {
    const QString src = QStringLiteral("\\documentclass{article}\n"
                                       "\\begin{document}\n正文。\n"
                                       "\\end{document}\n");
    DocumentModel model(src);
    EditorCommands commands(&model, &model.commands());
    QVERIFY(commands.insertTable(2, 2));
    const QString withTable = model.source();
    QVERIFY(withTable.contains(QStringLiteral("\\begin{tabular}")));
    const int at = withTable.indexOf(QStringLiteral("\\begin{tabular}"));
    QVERIFY(commands.deleteAt(at, withTable.indexOf(QStringLiteral("\\end{tabular}"), at) +
                                   QStringLiteral("\\end{tabular}\n").size() - at));
    QCOMPARE(model.source(), src);
}

void TestEditorCommands::viewInsertUsesViewCoordinates() {
    DocumentModel model(QStringLiteral("\\section{标题}\n正文。"));
    EditorCommands commands(&model, &model.commands());
    const int viewPos = model.project().viewText.indexOf(QStringLiteral("正文"));
    QVERIFY(viewPos >= 0);
    QVERIFY(commands.insertSnippetAtView(viewPos + 1, QStringLiteral("插入")));
    QVERIFY(model.source().contains(QStringLiteral("插入")));
    QVERIFY(model.commands().canUndo());
}

QTEST_MAIN(TestEditorCommands)
#include "test_editor_commands.moc"
