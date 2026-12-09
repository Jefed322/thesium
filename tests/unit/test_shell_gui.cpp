#include <QtTest>

#include <QApplication>
#include <QMainWindow>
#include <QListWidget>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextOption>

#include "AppSettings.h"
#include "IncrementalParser.h"
#include "ChapterOutline.h"
#include "CompileLogPanel.h"
#include "LatexModeShell.h"
#include "ModeHost.h"
#include "WordModeShell.h"

#include "RibbonBar.h"
#include "SourceEditor.h"
#include "StructureConverter.h"
#include "VisualEditor.h"

using namespace paper;

class TestShellGui : public QObject {
    Q_OBJECT

private slots:
    void switchKeepsBothShellsAlive();
    void shellsHaveDistinctChrome();
    void layoutRoundtrip();
    void outlineReflectsStructure();
    void fullNavigatorGroupsAndFilter();
    void compileLogShowsErrors();
    void compileLogEngineFailureIsNotZeroErrors();
    void paperKeepsA4AspectRatio();
    void outlinePaneIsWidthCapped();
    void sourceEditorWrapsToViewport();
};

void TestShellGui::switchKeepsBothShellsAlive() {
    QMainWindow window;
    SourceEditor* src = new SourceEditor(nullptr);
    VisualEditor* vis = new VisualEditor(nullptr);
    RibbonBar* ribbon = new RibbonBar(nullptr);
    auto* latex = new LatexModeShell(src, nullptr);
    auto* word = new WordModeShell(vis, ribbon, nullptr);

    ModeHost host(&window);
    host.registerShell(0, latex);
    host.registerShell(1, word);

    QVERIFY(host.switchTo(0));
    QCOMPARE(window.centralWidget(), latex->rootWidget());
    QVERIFY(host.switchTo(1));
    QCOMPARE(window.centralWidget(), word->rootWidget());
    QVERIFY(latex->rootWidget()->parent() == &window);  // 旧壳仍存活并保留父级
    QVERIFY(host.switchTo(0));
    QCOMPARE(window.centralWidget(), latex->rootWidget());
    QVERIFY(word->rootWidget()->parent() == &window);
}

void TestShellGui::shellsHaveDistinctChrome() {
    auto* latex = new LatexModeShell(new SourceEditor(nullptr), nullptr);
    auto* word = new WordModeShell(new VisualEditor(nullptr), new RibbonBar(nullptr), nullptr);
    QVERIFY(latex->rootWidget() != word->rootWidget());
    QVERIFY(latex->menuBar() != word->menuBar());
    QVERIFY(latex->statusBar() != word->statusBar());
    QVERIFY(latex->toolBar() != word->toolBar());
    QVERIFY(latex->logPanel() != nullptr);   // 仅 LaTeX 壳有编译日志
    QVERIFY(word->ribbonBar() != nullptr);   // 仅 Word 壳有 Ribbon
    QVERIFY(word->paperPage() != nullptr);
    QVERIFY(word->rootWidget()->findChildren<SourceEditor*>().isEmpty());  // Word 壳无源码窗格
}

void TestShellGui::layoutRoundtrip() {
    AppConfig config = AppConfig::defaults();
    auto* latex = new LatexModeShell(new SourceEditor(nullptr), nullptr);
    auto* word = new WordModeShell(new VisualEditor(nullptr), new RibbonBar(nullptr), nullptr);
    latex->saveLayout(config);
    word->saveLayout(config);
    QVERIFY(config.latexShellSplitRatio.contains(QLatin1Char(':')));
    QVERIFY(config.latexEditorLogRatio.contains(QLatin1Char(':')));
    QVERIFY(config.wordShellNavRatio.contains(QLatin1Char(':')));
    latex->restoreLayout(config);
    word->restoreLayout(config);
}

void TestShellGui::outlineReflectsStructure() {
    const QString src = QStringLiteral("\\section{一}\nA\n\\subsection{二}\nB\n");
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(src);
    const StructureTree tree = StructureConverter::fromAst(ast, src);
    auto* latex = new LatexModeShell(new SourceEditor(nullptr), nullptr);
    latex->outline()->setHeadings(tree.headings());
    QCOMPARE(latex->outline()->topLevelItemCount(), 1);
    QCOMPARE(latex->outline()->topLevelItem(0)->childCount(), tree.headings().size());
    QVERIFY(latex->outline()->topLevelItem(0)->child(0)->text(0).contains(QStringLiteral("一")));
}

void TestShellGui::fullNavigatorGroupsAndFilter() {
    const QString src = QStringLiteral(
        "\\section{引言}\n"
        "见 \\cite{alpha} 与 \\label{eq:one}。\n"
        "公式 $E=mc^2$。\n");
    IncrementalParser parser;
    StructureTree tree = StructureConverter::fromAst(parser.parseFull(src), src);

    ChapterOutline outline;
    QMap<QString, QList<int>> missing;
    missing.insert(QStringLiteral("alpha"), {2});
    outline.setFullStructure(tree, missing, {3});

    QCOMPARE(outline.topLevelItemCount(), 7);
    QVERIFY(outline.topLevelItem(0)->childCount() >= 1);
    QVERIFY(outline.topLevelItem(5)->childCount() == 1);  // 断链
    QVERIFY(outline.topLevelItem(6)->childCount() == 1);  // 编译错误

    outline.setFilter(QStringLiteral("alpha"));
    QVERIFY(outline.topLevelItem(5)->child(0)->isHidden() == false);
    QVERIFY(outline.topLevelItem(0)->isHidden() == true);
}

void TestShellGui::compileLogShowsErrors() {
    auto* latex = new LatexModeShell(new SourceEditor(nullptr), nullptr);
    CompileResult result;
    result.ok = false;
    result.log = QStringLiteral("line 3: undefined control sequence");
    result.durationMs = 321;
    CompileError err;
    err.line = 5;
    err.message = QStringLiteral("undefined control sequence");
    err.kind = QStringLiteral("error");
    result.errors.append(err);
    latex->logPanel()->setResult(result, 2);
    QCOMPARE(latex->logPanel()->findChild<QListWidget*>()->count(), 1);
    QVERIFY(latex->logPanel()->findChild<QLabel*>()->text().contains(QStringLiteral("1 错误")));
}

void TestShellGui::compileLogEngineFailureIsNotZeroErrors() {
    // 场景：引擎根本没跑起来（缓存目录不可写 / panic），日志里没有可解析的文档错误。
    // 6.1.2 之前这里会显示「编译失败 · 0 错误 · 0 警告」，把「引擎失败」误导成「文档没问题」。
    auto* latex = new LatexModeShell(new SourceEditor(nullptr), nullptr);
    CompileResult result;
    result.ok = false;
    result.log = QStringLiteral("thread 'main' panicked at src/config.rs:154:18:\n"
                                "called `Result::unwrap()` on an `Err` value: 拒绝访问。 (os error 5)");
    result.durationMs = 12;
    latex->logPanel()->setResult(result, 0);

    QVERIFY(latex->logPanel()->engineFailure());
    QCOMPARE(latex->logPanel()->errorCount(), 0);
    const QString summary = latex->logPanel()->findChild<QLabel*>(
        QStringLiteral("compileLogSummary"))->text();
    QVERIFY2(summary.contains(QStringLiteral("引擎")), qPrintable(summary));
    QVERIFY2(!summary.contains(QStringLiteral("0 错误")), qPrintable(summary));
    // 完整日志必须留住，供「复制日志」导出给开发者。
    QVERIFY(latex->logPanel()->findChild<QPlainTextEdit*>(
        QStringLiteral("compileLogText"))->toPlainText().contains(QStringLiteral("os error 5")));
}

void TestShellGui::paperKeepsA4AspectRatio() {
    // 6.1.2 之前纸张宽度被 qMax(360, width()-72) 单独压窄、高度固定 1123，
    // 容器一窄就出现 360×1123（宽高比 0.32）的「竖条纸」。
    auto* word = new WordModeShell(new VisualEditor(nullptr), new RibbonBar(nullptr), nullptr);
    word->rootWidget()->resize(520, 800);
    word->rootWidget()->show();
    QTest::qWait(80);
    QWidget* sheet = word->rootWidget()->findChild<QWidget*>(QStringLiteral("paperSheet"));
    QVERIFY(sheet);
    QVERIFY(sheet->width() > 0);
    const double ratio = double(sheet->height()) / double(sheet->width());
    QVERIFY2(qAbs(ratio - 1.4142) < 0.04,
             qPrintable(QStringLiteral("A4 比例应为 1.414，实测 %1（纸张 %2×%3）")
                            .arg(ratio).arg(sheet->width()).arg(sheet->height())));
    word->rootWidget()->hide();
    delete word;
}

void TestShellGui::outlinePaneIsWidthCapped() {
    // 大纲区限宽 + 编辑器硬下限：编辑器不再成为「余数」被压成几十像素。
    auto* src = new SourceEditor(nullptr);
    auto* latex = new LatexModeShell(src, nullptr);
    QWidget* pane = latex->rootWidget()->findChild<QWidget*>(QStringLiteral("latexOutlinePane"));
    QVERIFY(pane);
    QVERIFY(pane->maximumWidth() <= 400);
    QVERIFY(pane->minimumWidth() >= 150);
    QVERIFY(src->minimumWidth() >= 400);
}

void TestShellGui::sourceEditorWrapsToViewport() {
    SourceEditor editor;
    editor.resize(420, 320);
    QCOMPARE(editor.lineWrapMode(), QPlainTextEdit::WidgetWidth);
    QVERIFY(editor.wordWrapMode() != QTextOption::NoWrap);
}

QTEST_MAIN(TestShellGui)
#include "test_shell_gui.moc"
