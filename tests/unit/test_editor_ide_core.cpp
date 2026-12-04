#include <QtTest>
#include <QCheckBox>

#include "SourceEditor.h"
#include "LatexCompleter.h"
#include "CodeFolding.h"
#include "LiveLinter.h"
#include "FindReplaceHelper.h"
#include "FindReplaceBar.h"

using namespace paper;

class TestEditorIdeCore : public QObject {
    Q_OBJECT
private slots:
    void highlighterTokenClassification();
    void completionTrigger();
    void foldingRanges();
    void lintDiagnostics();
    void regexReplace();
    void findBarOptions();
};

static bool hasType(const QVector<SemanticRange>& ranges, NodeType type) {
    for (const SemanticRange& range : ranges) {
        if (range.type == type) return true;
    }
    return false;
}

void TestEditorIdeCore::highlighterTokenClassification() {
    SourceEditor editor;
    editor.setPlainText(QStringLiteral(
        "\\section{Intro}\n\\textbf{bold} $\\alpha$ \\cite{key2020}\n"));
    editor.refreshIdeHelpers();
    const QVector<SemanticRange> ranges = editor.semanticRanges();
    QVERIFY(hasType(ranges, NodeType::Heading));
    QVERIFY(hasType(ranges, NodeType::Emphasis));
    QVERIFY(hasType(ranges, NodeType::MathInline));
    QVERIFY(hasType(ranges, NodeType::Cite));
}

void TestEditorIdeCore::completionTrigger() {
    const QString source = QStringLiteral("\\cite{demo2020} and \\cit");
    const QVector<CompletionItem> commands = LatexCompleter::suggest(source, source.size());
    bool found = false;
    for (const CompletionItem& item : commands) {
        if (item.insertion == QStringLiteral("cite")) found = true;
    }
    QVERIFY(found);

    const QString keySource = QStringLiteral("\\cite{demo2020} \\cite{de");
    const QVector<CompletionItem> keys = LatexCompleter::suggest(keySource, keySource.size());
    bool keyFound = false;
    for (const CompletionItem& item : keys) {
        if (item.insertion == QStringLiteral("demo2020")) keyFound = true;
    }
    QVERIFY(keyFound);
}

void TestEditorIdeCore::foldingRanges() {
    const QString source = QStringLiteral(
        "\\begin{document}\n"
        "\\begin{itemize}\n"
        "\\item first\n"
        "\\end{itemize}\n"
        "\\end{document}\n");
    const QVector<FoldRange> ranges = CodeFolding::ranges(source);
    bool itemize = false;
    for (const FoldRange& range : ranges) {
        if (range.summary.contains(QStringLiteral("itemize"))) itemize = true;
    }
    QVERIFY(itemize);
}

void TestEditorIdeCore::lintDiagnostics() {
    const QString source = QStringLiteral(
        "\\begin{document}\n"
        "\\cite{}\n"
        "\\begin{itemize}\n"
        "\\item unfinished\n"
        "\\end{document}\n");
    const QVector<LintIssue> issues = LiveLinter::lint(source);
    bool emptyCite = false;
    bool unclosedEnv = false;
    for (const LintIssue& issue : issues) {
        if (issue.error.message.contains(QStringLiteral("Empty citation"))) emptyCite = true;
        if (issue.error.message.contains(QStringLiteral("itemize"))) unclosedEnv = true;
        QVERIFY(!issue.advice.isEmpty());
    }
    QVERIFY(emptyCite);
    QVERIFY(unclosedEnv);
}

void TestEditorIdeCore::regexReplace() {
    FindReplaceOptions regex;
    regex.useRegex = true;
    QCOMPARE(FindReplaceHelper::replaceAll(QStringLiteral("ab12cd34"),
                                           QStringLiteral("[0-9]+"),
                                           QStringLiteral("#"), regex),
             QStringLiteral("ab#cd#"));

    FindReplaceOptions whole;
    whole.wholeWord = true;
    QCOMPARE(FindReplaceHelper::replaceAll(QStringLiteral("cat category cat"),
                                           QStringLiteral("cat"),
                                           QStringLiteral("dog"), whole),
             QStringLiteral("dog category dog"));

    FindReplaceOptions sensitive;
    sensitive.caseSensitive = true;
    QCOMPARE(FindReplaceHelper::replaceAll(QStringLiteral("Alpha alpha"),
                                           QStringLiteral("Alpha"),
                                           QStringLiteral("Beta"), sensitive),
             QStringLiteral("Beta alpha"));
}

void TestEditorIdeCore::findBarOptions() {
    FindReplaceBar bar;
    FindReplaceOptions options;
    options.useRegex = true;
    options.caseSensitive = true;
    options.wholeWord = true;
    bar.setOptions(options);
    const FindReplaceOptions actual = bar.options();
    QVERIFY(actual.useRegex);
    QVERIFY(actual.caseSensitive);
    QVERIFY(actual.wholeWord);
    QVERIFY(bar.findChild<QCheckBox*>(QStringLiteral("findOptionRegex")) != nullptr);
}

QTEST_MAIN(TestEditorIdeCore)
#include "test_editor_ide_core.moc"
