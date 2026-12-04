#include <QtTest>
#include <QComboBox>
#include <QKeySequenceEdit>
#include <QLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>

#include "SourceEditor.h"
#include "EditorInteraction.h"
#include "SymbolPanel.h"
#include "CommandWizardDialog.h"
#include "KeymapDialog.h"

using namespace paper;

class TestEditorInteractionGui : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void smartIndent();
    void columnAndMultiCursor();
    void symbolPanel();
    void commandWizard();
    void keymapPersistence();
};

void TestEditorInteractionGui::initTestCase() {
    static QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
}

void TestEditorInteractionGui::smartIndent() {
    const QString source = QStringLiteral("\\begin{figure}\n");
    QCOMPARE(EditorInteraction::indentForNextLine(source, source.size()),
             QStringLiteral("  "));
    QCOMPARE(EditorInteraction::indentForNextLine(QStringLiteral("    \\end{figure}"),
                                                  16),
             QStringLiteral("  "));

    SourceEditor editor;
    editor.setPlainText(source);
    QTextCursor cursor = editor.textCursor();
    cursor.movePosition(QTextCursor::End);
    editor.setTextCursor(cursor);
    QTest::keyClick(&editor, Qt::Key_Return);
    QVERIFY(editor.toPlainText().contains(QStringLiteral("\n  ")));
}

void TestEditorInteractionGui::columnAndMultiCursor() {
    const QString source = QStringLiteral("alpha\nbeta\ngamma");
    const ColumnSelection selection = EditorInteraction::columnSelection(source, 0, 11);
    QVERIFY(selection.lines.size() >= 2);
    QVERIFY(selection.text.contains(QStringLiteral("alpha")));

    QVector<int> cursors;
    const QString edited = EditorInteraction::applyMultiCursor(
        QStringLiteral("abcabc"), QVector<int>{0, 3}, QStringLiteral("X"), &cursors);
    QCOMPARE(edited, QStringLiteral("XabcXabc"));
    QCOMPARE(cursors.size(), 2);
}

void TestEditorInteractionGui::symbolPanel() {
    SymbolPanel panel;
    QCOMPARE(panel.objectName(), QStringLiteral("symbolPanel"));
    QVERIFY(panel.findChild<QLayout*>(QStringLiteral("symbolGrid")) != nullptr);
    QVERIFY(SymbolPanel::symbols(QStringLiteral("希腊字母")).contains(QStringLiteral("\\alpha")));

    QSignalSpy spy(&panel, &SymbolPanel::symbolSelected);
    const QList<QPushButton*> buttons = panel.findChildren<QPushButton*>(QStringLiteral("symbolButton"));
    QVERIFY(!buttons.isEmpty());
    buttons.first()->click();
    QCOMPARE(spy.count(), 1);
}

void TestEditorInteractionGui::commandWizard() {
    CommandWizardDialog dialog;
    QCOMPARE(dialog.objectName(), QStringLiteral("commandWizardDialog"));
    auto* argument = dialog.findChild<QLineEdit*>(QStringLiteral("wizardArgument"));
    QVERIFY(argument != nullptr);
    argument->setText(QStringLiteral("Sample Table"));
    dialog.regenerate();
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\begin{tabular}{ccc}")));
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\caption{Sample Table}")));

    auto* type = dialog.findChild<QComboBox*>(QStringLiteral("wizardType"));
    QVERIFY(type != nullptr);
    type->setCurrentIndex(3);
    argument->setText(QStringLiteral("key2024"));
    QCOMPARE(dialog.generatedLatex(), QStringLiteral("\\cite{key2024}"));
}

void TestEditorInteractionGui::keymapPersistence() {
    KeymapDialog dialog;
    QCOMPARE(dialog.objectName(), QStringLiteral("keymapDialog"));
    QVERIFY(dialog.findChild<QTableWidget*>(QStringLiteral("keymapTable")) != nullptr);
    dialog.setShortcut(QStringLiteral("查找"), QKeySequence(QStringLiteral("Ctrl+F")));
    dialog.save();

    KeymapDialog restored;
    QCOMPARE(restored.shortcut(QStringLiteral("查找")), QKeySequence(QStringLiteral("Ctrl+F")));
}

QTEST_MAIN(TestEditorInteractionGui)
#include "test_editor_interaction_gui.moc"
