#include <QtTest>

#include "DocumentModel.h"
#include "RevisionModel.h"
#include "SpellCheckService.h"
#include "TableCellEdit.h"
#include "FindReplaceBar.h"
#include "RevisionDialog.h"

#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>

using namespace paper;

class TestV55 : public QObject {
    Q_OBJECT

private slots:
    void tableCellEditIsScopedAndEscaped();
    void complexTableIsRejected();
    void revisionHunksAcceptAndReject();
    void revisionHunkWithStructureIsManualOnly();
    void spellCheckDoesNotModifySource();
    void findReplaceBarEmitsReplacement();
    void revisionDialogProducesMergedSource();
};

void TestV55::tableCellEditIsScopedAndEscaped() {
    const QString src = QStringLiteral(
        "\\begin{document}\n"
        "\\begin{tabular}{lc}alpha & beta \\\\ gamma & delta\\end{tabular}\n"
        "\\end{document}\n");
    DocumentModel doc(src);
    const AstNode* table = doc.sourceMap().nodeAtSource(src.indexOf(QStringLiteral("\\begin{tabular}")) + 2);
    QVERIFY(table);
    QCOMPARE(table->type, NodeType::Table);

    const TableCellParseResult parsed = TableCellEdit::parse(src, table);
    QVERIFY2(parsed.ok, qPrintable(parsed.error));
    QCOMPARE(parsed.cells.size(), 4);
    QCOMPARE(parsed.cells.at(1).text.trimmed(), QStringLiteral("beta"));

    const NodeEdit edit = TableCellEdit::replaceCell(src, table, 0, 1, QStringLiteral("a&b}c"));
    QVERIFY2(edit.ok, qPrintable(edit.error));
    const int cursor = -1;
    const QString updated = NodeEditor::applyEdits(src, {edit}, nullptr);
    QVERIFY(updated.contains(QStringLiteral("a\\&b\\}c")));
    QVERIFY(updated.contains(QStringLiteral("alpha")));
    QVERIFY(updated.contains(QStringLiteral("gamma")));
    Q_UNUSED(cursor);
}

void TestV55::complexTableIsRejected() {
    const QString src = QStringLiteral(
        "\\begin{document}\n"
        "\\begin{tabular}{lc}\\multicolumn{2}{c}{x} & y\\end{tabular}\n"
        "\\end{document}\n");
    DocumentModel doc(src);
    const AstNode* table = doc.sourceMap().nodeAtSource(src.indexOf(QStringLiteral("\\begin{tabular}")) + 2);
    QVERIFY(table);
    const TableCellParseResult parsed = TableCellEdit::parse(src, table);
    QVERIFY(!parsed.ok);
    QVERIFY(parsed.error.contains(QStringLiteral("合并单元格")));
    const NodeEdit edit = TableCellEdit::replaceCell(src, table, 0, 0, QStringLiteral("z"));
    QVERIFY(!edit.ok);
    QCOMPARE(edit.inserted, QString());
}

void TestV55::revisionHunksAcceptAndReject() {
    const QString before = QStringLiteral("\\section{A}\nold line\nkeep\n\\end{document}\n");
    const QString after = QStringLiteral("\\section{A}\nnew line\nkeep\n\\end{document}\n");
    QVector<RevisionHunk> hunks = RevisionModel::build(before, after);
    QCOMPARE(hunks.size(), 1);
    QVERIFY(hunks.at(0).canApply);
    QVERIFY(hunks.at(0).newLines.contains(QStringLiteral("new line")));

    hunks[0].accepted = false;
    QCOMPARE(RevisionModel::apply(before, hunks), before);
    hunks[0].accepted = true;
    QCOMPARE(RevisionModel::apply(before, hunks), after);
}

void TestV55::revisionHunkWithStructureIsManualOnly() {
    const QString before = QStringLiteral("a\nb\n");
    const QString after = QStringLiteral("a\n\\begin{tabular}{l}x\\end{tabular}\n");
    const QVector<RevisionHunk> hunks = RevisionModel::build(before, after);
    QVERIFY(!hunks.isEmpty());
    QVERIFY(!hunks.first().canApply);
    QCOMPARE(RevisionModel::apply(before, hunks), before);
}

void TestV55::spellCheckDoesNotModifySource() {
    const QString src = QStringLiteral("This paragraf contains a misteke. $beta$ \\cite{key2020}");
    const QString snapshot = src;
    const QVector<SpellIssue> issues = SpellCheckService::checkEnglish(src);
    QCOMPARE(src, snapshot);
    if (SpellCheckService::available()) {
        bool found = false;
        for (const SpellIssue& issue : issues) {
            if (issue.word.compare(QStringLiteral("paragraf"), Qt::CaseInsensitive) == 0) found = true;
        }
        QVERIFY(found);
    }
}

void TestV55::findReplaceBarEmitsReplacement() {
    FindReplaceBar bar;
    auto* find = bar.findChild<QLineEdit*>(QStringLiteral("visualFindInput"));
    auto* replace = bar.findChild<QLineEdit*>(QStringLiteral("visualReplaceInput"));
    QVERIFY(find && replace);
    find->setText(QStringLiteral("alpha"));
    replace->setText(QStringLiteral("beta"));
    QSignalSpy spy(&bar, &FindReplaceBar::replaceAllRequested);
    const QList<QPushButton*> buttons = bar.findChildren<QPushButton*>();
    bool clicked = false;
    for (QPushButton* button : buttons) {
        if (button->text() == QStringLiteral("全部替换")) { button->click(); clicked = true; break; }
    }
    QVERIFY(clicked);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("alpha"));
    QCOMPARE(spy.at(0).at(1).toString(), QStringLiteral("beta"));
}

void TestV55::revisionDialogProducesMergedSource() {
    const QString before = QStringLiteral("a\nold\nkeep\n");
    const QString after = QStringLiteral("a\nnew\nkeep\n");
    RevisionDialog dialog(before, after);
    QCOMPARE(dialog.windowTitle(), QStringLiteral("文档比较"));
    QVERIFY(dialog.hasChanges());
    QCOMPARE(dialog.mergedResult(), after);
    auto* list = dialog.findChild<QListWidget*>();
    QVERIFY(list);
    QVERIFY(list->count() >= 1);
    for (int i = 0; i < list->count(); ++i) list->item(i)->setCheckState(Qt::Unchecked);
    QCOMPARE(dialog.mergedResult(), before);
}

QTEST_MAIN(TestV55)
#include "test_v55.moc"
