#include <QtTest>
#include <QApplication>
#include <QDialog>
#include <QListWidget>
#include <QTextBrowser>

#include "CompileIssueAdvisor.h"
#include "CompileLogPanel.h"
#include "CompileService.h"

using namespace paper;

class TestCompileIssueAdvice : public QObject {
    Q_OBJECT

private slots:
    void missingCharacterHasChineseTranslationAndLatexFix();
    void commonSymbolsMapToLatexCommands();
    void invalidCharacterAndHyperrefAreTranslated();
    void parseLogClassifiesMissingCharacterAsWarning();
    void logPanelShowsTranslationAndClickOpensAdvice();
};

void TestCompileIssueAdvice::missingCharacterHasChineseTranslationAndLatexFix() {
    CompileError error;
    error.file = QStringLiteral("main.tex");
    error.line = 48;
    error.kind = QStringLiteral("warning");
    error.message = QStringLiteral("Missing character: There is no α (U+03B1) in font "
                                   "[lmroman12-regular]:mapping=tex-text;!");

    const IssueAdvice advice = CompileIssueAdvisor::advise(error);
    QVERIFY(advice.title.contains(QStringLiteral("字体")));
    QVERIFY(advice.translation.contains(QStringLiteral("U+03B1")));
    QVERIFY(advice.translation.contains(QStringLiteral("显示为空白")));
    QVERIFY(!advice.steps.isEmpty());
    QCOMPARE(advice.replacement, QStringLiteral("$\\alpha$"));
}

void TestCompileIssueAdvice::commonSymbolsMapToLatexCommands() {
    const struct {
        const char* message;
        const char* expected;
    } cases[] = {
        {"Missing character: There is no ≥ (U+2265) in font [lmroman12-regular]", "$\\geq$"},
        {"Missing character: There is no ′ (U+2032) in font [lmroman12-regular]", "$^\\prime$"},
        {"Missing character: There is no ₅ (U+2085) in font [lmroman12-regular]", "$_5$"},
        {"Missing character: There is no ∣ (U+2223) in font [lmroman12-regular]", "$\\mid$"},
    };
    for (const auto& item : cases) {
        CompileError error;
        error.message = QString::fromUtf8(item.message);
        const IssueAdvice advice = CompileIssueAdvisor::advise(error);
        QCOMPARE(advice.replacement, QString::fromUtf8(item.expected));
    }

    CompileError zeroWidth;
    zeroWidth.message = QStringLiteral("Missing character: There is no U+200B in font [lmroman12-regular]");
    QVERIFY(CompileIssueAdvisor::advise(zeroWidth).replacement.contains(QStringLiteral("删除")));
}

void TestCompileIssueAdvice::invalidCharacterAndHyperrefAreTranslated() {
    CompileError invalid;
    invalid.kind = QStringLiteral("error");
    invalid.message = QStringLiteral("Text line contains an invalid character");
    const IssueAdvice invalidAdvice = CompileIssueAdvisor::advise(invalid);
    QVERIFY(invalidAdvice.title.contains(QStringLiteral("无效字符")));
    QVERIFY(invalidAdvice.translation.contains(QStringLiteral("无效字符")));
    QVERIFY(invalidAdvice.steps.size() >= 3);

    CompileError hyperref;
    hyperref.kind = QStringLiteral("warning");
    hyperref.message = QStringLiteral("Package hyperref Warning: Rerun to get /PageLabels entry.");
    const IssueAdvice hyperrefAdvice = CompileIssueAdvisor::advise(hyperref);
    QVERIFY(hyperrefAdvice.title.contains(QStringLiteral("页码")));
    QVERIFY(hyperrefAdvice.translation.contains(QStringLiteral("重新编译")));
    QVERIFY(hyperrefAdvice.replacement.isEmpty());
}

void TestCompileIssueAdvice::parseLogClassifiesMissingCharacterAsWarning() {
    const QString log = QStringLiteral(
        "main.tex:48: Missing character: There is no α (U+03B1) in font [lmroman12-regular]!\n"
        "main.tex:93: Text line contains an invalid character\n"
        "Package hyperref Warning: Rerun to get /PageLabels entry.\n");
    const QVector<CompileError> errors = CompileService::parseLog(log);
    QCOMPARE(errors.size(), 3);
    QCOMPARE(errors.at(0).kind, QStringLiteral("warning"));
    QCOMPARE(errors.at(1).kind, QStringLiteral("error"));
    QCOMPARE(errors.at(2).kind, QStringLiteral("warning"));
}

void TestCompileIssueAdvice::logPanelShowsTranslationAndClickOpensAdvice() {
    CompileResult result;
    result.ok = false;
    result.durationMs = 1200;
    result.log = QStringLiteral("main.tex:48: Missing character: There is no β (U+03B2) in font "
                                "[lmroman12-regular]:mapping=tex-text;!");
    CompileError error;
    error.file = QStringLiteral("main.tex");
    error.line = 48;
    error.kind = QStringLiteral("warning");
    error.message = result.log;
    result.errors.append(error);

    CompileLogPanel panel;
    panel.setResult(result, 0);
    QCOMPARE(panel.warningCount(), 1);
    QCOMPARE(panel.errorCount(), 0);

    auto* list = panel.findChild<QListWidget*>(QStringLiteral("compileErrorList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 1);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("中文")));
    QVERIFY(list->item(0)->text().contains(QStringLiteral("字体里没有")));

    const QRect rect = list->visualItemRect(list->item(0));
    QVERIFY(!rect.isEmpty());
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::KeyboardModifiers(), rect.center());
    QApplication::processEvents();

    auto* dialog = panel.findChild<QDialog*>(QStringLiteral("issueAdviceDialog"));
    QVERIFY(dialog);
    QVERIFY(dialog->isVisible());
    auto* body = dialog->findChild<QTextBrowser*>(QStringLiteral("issueAdviceBody"));
    QVERIFY(body);
    const QString text = body->toPlainText();
    QVERIFY(text.contains(QStringLiteral("中文解释")));
    QVERIFY(text.contains(QStringLiteral("解决步骤")));
    QVERIFY(text.contains(QStringLiteral("$\\beta$")));
    QVERIFY(text.contains(QStringLiteral("编译器原文")));
}

QTEST_MAIN(TestCompileIssueAdvice)
#include "test_compile_issue_advice.moc"
