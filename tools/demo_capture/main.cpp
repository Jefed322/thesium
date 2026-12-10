// 功能演示素材捕获：用软件真实的 Qt 组件离屏渲染"写一篇论文"的全过程并导出 PNG。
// 画面全部来自真实组件；鼠标操作由程序按时间线驱动。非产品依赖。
#include <QApplication>
#include <QMainWindow>
#include <QSplitter>
#include <QDockWidget>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QScrollBar>
#include <QComboBox>
#include <QMenuBar>
#include <QMenu>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QTimer>
#include <QMetaObject>
#include <functional>

#include "editor/SourceEditor.h"
#include "editor/VisualEditor.h"
#include "ui/Theme.h"
#include "preview/PdfPreview.h"
#include "ui/RibbonBar.h"
#include "ui/PaperPageWidget.h"
#include "shell/ChapterOutline.h"
#include "shell/LatexModeShell.h"
#include "shell/WordModeShell.h"
#include "shell/ModeHost.h"
#include "ui/BibliographyPanel.h"
#include "LocalLibrary.h"
#include "DocumentModel.h"
#include "IncrementalParser.h"
#include "StructureConverter.h"

using namespace paper;

static QFile g_log;
static void log(const QString& s) {
    if (g_log.isOpen()) {
        g_log.write((s + "\n").toUtf8());
        g_log.flush();
    }
}
static void saveFrame(QWidget* w, const QString& name, const QString& outDir) {
    QPixmap pm = w->grab();
    const QString path = outDir + "/" + name + ".png";
    bool ok = pm.save(path, "PNG");
    log(QString("FRAME %1 ok=%2 %3x%4").arg(name).arg(ok).arg(pm.width()).arg(pm.height()));
}

// 论文逐步演进的源码快照
static const QString S0 = QStringLiteral("");
static const QString S1 = QStringLiteral(
    "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
    "\\usepackage{amsmath,amssymb,geometry,hyperref}\n"
    "\\title{水库浮游生物群落的时空格局与组装机制研究}\n"
    "\\author{张三 \\quad 李四}\n"
    "\\date{2026 年 11 月}\n");
static const QString S2 = QStringLiteral(
    "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
    "\\usepackage{amsmath,amssymb,geometry,hyperref}\n"
    "\\title{水库浮游生物群落的时空格局与组装机制研究}\n"
    "\\author{张三 \\quad 李四}\n"
    "\\date{2026 年 11 月}\n"
    "\\begin{document}\n"
    "\\maketitle\n"
    "\\begin{abstract}\n"
    "本文以亚热带营养型水库为研究对象，分析浮游生物群落的时空分布规律与组装机制。\n"
    "\\end{abstract}\n"
    "\\end{document}\n");
static const QString S3 = QStringLiteral(
    "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
    "\\usepackage{amsmath,amssymb,geometry,hyperref}\n"
    "\\title{水库浮游生物群落的时空格局与组装机制研究}\n"
    "\\author{张三 \\quad 李四}\n"
    "\\date{2026 年 11 月}\n"
    "\\begin{document}\n"
    "\\maketitle\n"
    "\\begin{abstract}\n"
    "本文以亚热带营养型水库为研究对象，分析浮游生物群落的时空分布规律与组装机制。\n"
    "\\end{abstract}\n"
    "\\section{引言}\n"
    "浮游生物是水生态系统的初级生产者与关键指示类群。近年来，群落生态学理论强调\n"
    "确定性选择与随机性漂变共同塑造生物多样性。\n"
    "\\end{document}\n");
static const QString S4 = QStringLiteral(
    "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
    "\\usepackage{amsmath,amssymb,geometry,hyperref}\n"
    "\\title{水库浮游生物群落的时空格局与组装机制研究}\n"
    "\\author{张三 \\quad 李四}\n"
    "\\date{2026 年 11 月}\n"
    "\\begin{document}\n"
    "\\maketitle\n"
    "\\begin{abstract}\n"
    "本文以亚热带营养型水库为研究对象，分析浮游生物群落的时空分布规律与组装机制。\n"
    "\\end{abstract}\n"
    "\\section{引言}\n"
    "浮游生物是水生态系统的初级生产者与关键指示类群（Knuth, 1984）\\cite{knuth1984}。\n"
    "近年来，群落生态学理论强调确定性选择与随机性漂变共同塑造生物多样性"
    "（Lamport, 1994）\\cite{lamport1994}。\n"
    "\\section{研究方法}\n"
    "采用 Shannon 指数表征群落多样性：\n"
    "\\begin{equation}\n"
    "H' = -\\sum_{i=1}^{S} p_i \\ln p_i\n"
    "\\end{equation}\n"
    "\\section{结果与讨论}\n"
    "共记录浮游植物 86 种、浮游动物 43 种，丰水期多样性显著高于枯水期。\n"
    "\\end{document}\n");

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PaperStudio"));
    QCoreApplication::setApplicationName(QStringLiteral("PaperStudio"));

    // 统一主题：字体栈 + palette + 内嵌 QSS（离屏下同样生效）
    // 第二个参数传 dark 可生成暗色演示素材
    const bool dark = argc > 2 && QString::fromLocal8Bit(argv[2]).compare(
                          QStringLiteral("dark"), Qt::CaseInsensitive) == 0;
    paper::theme::apply(&app, dark ? paper::theme::Mode::Dark
                                   : paper::theme::Mode::Light);
    // 离屏平台字形回退：预加载系统中文字体文件
    const QString fontDir = QStringLiteral("C:/Windows/Fonts");
    QFontDatabase::addApplicationFont(fontDir + "/msyh.ttc");
    QFontDatabase::addApplicationFont(fontDir + "/simsun.ttc");

    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                    : QStringLiteral("frames");
    QDir().mkpath(outDir);
    g_log.setFileName(outDir + "/capture.log");
    g_log.open(QIODevice::WriteOnly | QIODevice::Truncate);
    log(QString("START outDir=%1").arg(outDir));

    // ---- 演示舞台：真实组件组装 ----
    QMainWindow win;
    win.setWindowTitle(QStringLiteral("Thesium · 论文编辑器 (v5.3)"));
    win.resize(1600, 1000);

    // 菜单栏：让离屏帧能验证 QSS 的菜单/菜单项样式
    QMenuBar* mb = win.menuBar();
    mb->addMenu(QStringLiteral("文件"))->addAction(QStringLiteral("打开 .tex…"));
    mb->addMenu(QStringLiteral("编辑"))->addAction(QStringLiteral("撤销"));
    mb->addMenu(QStringLiteral("文献"))->addAction(QStringLiteral("检查引用断链"));
    mb->addMenu(QStringLiteral("编译"))->addAction(QStringLiteral("编译 PDF"));
    mb->addMenu(QStringLiteral("视图"))->addAction(QStringLiteral("可视化模式"));
    mb->addMenu(QStringLiteral("帮助"))->addAction(QStringLiteral("检查更新…"));

    QToolBar* bar = win.addToolBar(QStringLiteral("主工具栏"));
    QPushButton* btnSource = new QPushButton(QStringLiteral("源码模式"));
    QPushButton* btnVisual = new QPushButton(QStringLiteral("可视化模式"));
    QPushButton* btnCompile = new QPushButton(QStringLiteral("编译 PDF"));
    btnSource->setObjectName(QStringLiteral("modeSource"));
    btnSource->setCheckable(true);
    btnSource->setChecked(true);
    btnVisual->setObjectName(QStringLiteral("modeVisual"));
    btnVisual->setCheckable(true);
    btnCompile->setObjectName(QStringLiteral("compileButton"));
    QLabel* status = new QLabel(QStringLiteral("就绪"));
    status->setObjectName(QStringLiteral("statusLabel"));
    bar->addWidget(btnSource);
    bar->addWidget(btnVisual);
    bar->addSeparator();
    bar->addWidget(btnCompile);
    bar->addWidget(status);

    // WPS 风格多页签 Ribbon：v5.3 起由 Word Shell 直接托管
    RibbonBar* ribbon = new RibbonBar(nullptr);
    ribbon->addAction(0, QStringLiteral("字体"), QStringLiteral("B"), QStringLiteral("formatBold"), true)
        ->setChecked(true);
    ribbon->addAction(0, QStringLiteral("字体"), QStringLiteral("I"), QStringLiteral("formatItalic"), true);
    ribbon->addAction(0, QStringLiteral("字体"), QStringLiteral("U"), QStringLiteral("formatUnderline"), true);
    QComboBox* styleCombo = ribbon->addComboBox(0, QStringLiteral("字体"), QStringLiteral("formatStyleCombo"),
        {QStringLiteral("正文"), QStringLiteral("标题 1"), QStringLiteral("标题 2"), QStringLiteral("标题 3")});
    styleCombo->setCurrentIndex(1);
    ribbon->addComboBox(0, QStringLiteral("字体"), QStringLiteral("formatFontSizeCombo"),
        {QStringLiteral("11"), QStringLiteral("12"), QStringLiteral("14")});
    ribbon->addAction(0, QStringLiteral("段落"), QStringLiteral("左对齐"), QStringLiteral("formatAlignLeft"), true);
    ribbon->addAction(0, QStringLiteral("段落"), QStringLiteral("居中"), QStringLiteral("formatAlignCenter"), true);
    ribbon->addAction(0, QStringLiteral("段落"), QStringLiteral("项目列表"), QStringLiteral("formatListBullet"), true);
    ribbon->addAction(1, QStringLiteral("内容"), QStringLiteral("插入表格"), QStringLiteral("insertTable"));
    ribbon->addAction(1, QStringLiteral("内容"), QStringLiteral("插入图片"), QStringLiteral("insertImage"));
    ribbon->addAction(2, QStringLiteral("纸张"), QStringLiteral("标尺"), QStringLiteral("pageRuler"), true);
    ribbon->addAction(3, QStringLiteral("文献"), QStringLiteral("文献面板"), QStringLiteral("refBibliography"));
    ribbon->addAction(4, QStringLiteral("校对"), QStringLiteral("PDF 预览"), QStringLiteral("reviewPdf"));
    ribbon->addAction(5, QStringLiteral("视图"), QStringLiteral("源码模式"), QStringLiteral("viewSource"), true)
        ->setChecked(true);
    ribbon->addAction(5, QStringLiteral("视图"), QStringLiteral("可视化模式"), QStringLiteral("viewVisual"), true);
    log("ribbon done");

    DocumentModel model;
    SourceEditor* src = new SourceEditor(&win);
    VisualEditor* vis = new VisualEditor(&win);
    src->setModel(&model);
    vis->setModel(&model);
    ModeHost host(&win);
    LatexModeShell* latexShell = new LatexModeShell(src, nullptr);
    WordModeShell* wordShell = new WordModeShell(vis, ribbon, nullptr);
    host.registerShell(0, latexShell);
    host.registerShell(1, wordShell);
    host.switchTo(0);
    PaperPageWidget* paper = wordShell->paperPage();
    log("editors done");

    // 文献面板
    const QString libPath = outDir + "/demo.bib";
    { QFile f(libPath); if (f.open(QIODevice::WriteOnly)) f.write("@article{knuth1984, title={The TeXbook}, author={Knuth, D. E.}, year={1984}}\n@article{lamport1994, title={LaTeX: A Document Preparation System}, author={Lamport, L.}, year={1994}}\n"); }
    PaperStudio::Bib::LocalLibrary lib(libPath);
    BibliographyPanel* bib = new BibliographyPanel(&lib, outDir, &win);
    log("bib done");

    // PDF 预览
    PdfPreview* pdf = new PdfPreview(&win);

    // 文献 + PDF 合并为右侧同一区域
    QTabWidget* sideTabs = new QTabWidget(&win);
    sideTabs->setObjectName(QStringLiteral("sidePanelTabs"));
    sideTabs->addTab(bib, QStringLiteral("文献"));
    sideTabs->addTab(pdf, QStringLiteral("PDF 预览"));
    sideTabs->setCurrentIndex(0);
    QDockWidget* sideDock = new QDockWidget(QStringLiteral("文献 / PDF 预览"), &win);
    sideDock->setObjectName(QStringLiteral("sideDock"));
    sideDock->setWidget(sideTabs);
    win.addDockWidget(Qt::RightDockWidgetArea, sideDock);
    win.resizeDocks({sideDock}, {480}, Qt::Horizontal);
    const QString pdfPath = QDir::cleanPath(QDir::currentPath() + "/../qa-real/video/build/main.pdf");
    log("pdf path=" + pdfPath + " exists=" + QString::number(QFile::exists(pdfPath)));

    win.show();
    app.processEvents();
    log("window shown");

    // ---- 时间线 ----
    auto refreshOutlines = [&]() {
        const StructureTree tree = StructureConverter::fromAst(model.ast(), model.source());
        latexShell->outline()->setHeadings(tree.headings());
        wordShell->outline()->setHeadings(tree.headings());
    };
    // 阶段 1：启动，空文档
    model.replaceAll(S0, "init"); src->setSourceSilently(model.source()); vis->renderProjection(); refreshOutlines();
    refreshOutlines();
    app.processEvents(); saveFrame(&win, "01_launch", outDir);

    // 阶段 2：写导言区（源码模式）
    model.replaceAll(S1, "preamble"); src->setSourceSilently(model.source()); vis->renderProjection(); refreshOutlines();
    status->setText(QStringLiteral("正在撰写导言区"));
    app.processEvents(); saveFrame(&win, "02_preamble", outDir);

    // 阶段 3：正文与摘要
    model.replaceAll(S2, "abstract"); src->setSourceSilently(model.source()); vis->renderProjection(); refreshOutlines();
    status->setText(QStringLiteral("撰写摘要"));
    app.processEvents(); saveFrame(&win, "03_abstract", outDir);

    // 阶段 4：章节正文
    model.replaceAll(S3, "body"); src->setSourceSilently(model.source()); vis->renderProjection(); refreshOutlines();
    status->setText(QStringLiteral("撰写引言"));
    app.processEvents(); saveFrame(&win, "04_body", outDir);

    // 阶段 5：插入文献引用 + 公式（源码模式，文献面板可见）
    model.replaceAll(S4, "cite"); src->setSourceSilently(model.source()); vis->renderProjection(); refreshOutlines();
    status->setText(QStringLiteral("插入文献引用与公式"));
    app.processEvents(); saveFrame(&win, "05_citations", outDir);

    // 阶段 6：切换到 Word 壳（整套界面替换：Ribbon + A4 纸张 + 状态栏）
    host.switchTo(1);
    status->setText(QStringLiteral("Word 模式 · Ribbon + A4 纸张 + 章节导航"));
    app.processEvents(); saveFrame(&win, "06_visual_mode", outDir);

    // 阶段 6b：切回 LaTeX IDE 壳（大纲 + 源码 + 编译日志，无纸张页）
    host.switchTo(0);
    status->setText(QStringLiteral("LaTeX 模式 · 章节大纲 + 源码 + 编译日志"));
    app.processEvents(); saveFrame(&win, "06b_split_ratio", outDir);

    // 阶段 6c：Ribbon 多页签（Word 壳专属）
    host.switchTo(1);
    ribbon->setCurrentTab(0);
    status->setText(QStringLiteral("Ribbon 多页签 · 开始/插入/页面/引用/审阅/视图"));
    app.processEvents(); saveFrame(&win, "06c_format_toolbar", outDir);

    // 阶段 7：可视化里选中标题节点（高亮展示语义渲染）
    vis->highlightNode(QStringLiteral("title"));
    app.processEvents(); saveFrame(&win, "07_visual_highlight", outDir);
    vis->highlightNode(QString());

    // 阶段 7b：插入图片受保护对象芯片
    QString withFigure = S4;
    withFigure.replace(QStringLiteral("\\end{document}\n"),
                       QStringLiteral("\\includegraphics[width=0.6\\textwidth]{figure.png}\n"
                                      "\\end{document}\n"));
    model.replaceAll(withFigure, "insert-image");
    src->setSourceSilently(model.source());
    vis->renderProjection(); refreshOutlines();
    vis->verticalScrollBar()->setValue(vis->verticalScrollBar()->maximum());
    status->setText(QStringLiteral("插入图片 · 受保护对象芯片，双击编辑属性"));
    app.processEvents(); saveFrame(&win, "07b_image_insert", outDir);
    model.replaceAll(S4, "restore");
    src->setSourceSilently(model.source());
    vis->renderProjection(); refreshOutlines();

    // 阶段 8：切到 PDF 预览标签（共享 dock 随界面移动）
    host.switchTo(0);
    sideTabs->setCurrentIndex(1);
    sideDock->show();
    app.processEvents();
    for (int i = 0; i < 6; ++i) app.processEvents();  // 先让 dock/滚动视口取得真实尺寸
    bool pdfOk = pdf->loadPdf(pdfPath);
    for (int i = 0; i < 12; ++i) app.processEvents();  // 等待连续滚动页首次渲染完成
    pdf->repaint();
    status->setText(pdfOk ? QStringLiteral("编译完成 · PDF 已生成 · 共 2 页") : QStringLiteral("PDF 加载失败"));
    log("pdf load result=" + QString::number(pdfOk));
    app.processEvents(); saveFrame(&win, "08_pdf_preview", outDir);

    // 阶段 9：放大查看
    pdf->zoomIn(); pdf->zoomIn(); pdf->zoomIn();
    app.processEvents(); saveFrame(&win, "09_pdf_zoom", outDir);

    // 阶段 10：翻到第 2 页
    pdf->gotoPage(2);
    app.processEvents(); saveFrame(&win, "10_pdf_page2", outDir);

    // 阶段 11：回到第 1 页继续放大
    pdf->gotoPage(1); pdf->zoomIn(); pdf->zoomIn();
    app.processEvents(); saveFrame(&win, "11_pdf_more_zoom", outDir);

    // 阶段 12：最终成稿全貌（Word 壳）
    host.switchTo(1);
    sideTabs->setCurrentIndex(1);
    status->setText(QStringLiteral("论文完成 · 两套独立界面 + 共享文献/PDF 面板"));
    app.processEvents(); saveFrame(&win, "12_final", outDir);

    log("DONE");
    g_log.close();
    return 0;
}
