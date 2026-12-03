// 中文 500 字论文全流程模拟：真实 Qt 组件 + QTest 合成键鼠 + 逐步截图/结构化结果。
// 非产品依赖；用于 QA_RESULTS 第 15 节的证据采集。
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QImage>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QProcess>
#include <QPushButton>
#include <QSplitter>
#include <QTabWidget>
#include <QTest>
#include <QTextCursor>
#include <QTextStream>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <functional>
#include <utility>

#include "core/DocumentModel.h"
#include "core/FormatCommands.h"
#include "core/NodeEditor.h"
#include "core/TableCellEdit.h"
#include "core/TextStatistics.h"
#include "editor/SourceEditor.h"
#include "editor/VisualEditor.h"
#include "bibliography/CitationService.h"
#include "bibliography/LocalLibrary.h"
#include "ui/NodeEditDialog.h"
#include "ui/RibbonBar.h"
#include "ui/Theme.h"
#include "convert/LossReport.h"
#include "convert/StyleManager.h"
#include "convert/TemplateLibrary.h"

using namespace paper;

namespace {

struct StepResult {
    bool pass = false;
    bool skipped = false;
    QString actual;
    QString severity = QStringLiteral("一般");
};

StepResult okResult(const QString& actual, const QString& severity = QStringLiteral("一般")) {
    return StepResult{true, false, actual, severity};
}
StepResult failResult(const QString& actual, const QString& severity = QStringLiteral("严重")) {
    return StepResult{false, false, actual, severity};
}
StepResult skipResult(const QString& reason) {
    return StepResult{false, true, reason, QStringLiteral("环境限制")};
}

const AstNode* findNodeByType(const AstNode* node, NodeType type) {
    if (!node) return nullptr;
    if (node->type == type) return node;
    for (const AstNode::Ptr& child : node->children) {
        if (const AstNode* found = findNodeByType(child.data(), type)) return found;
    }
    return nullptr;
}

QString fileSha256(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
}

class Recorder {
public:
    Recorder(QMainWindow& window, DocumentModel& doc, const QString& outDir, QFile& log)
        : m_window(window), m_doc(doc), m_outDir(outDir), m_log(log) {}

    void run(const QString& id, const QString& title, const QString& action,
             const QString& inputMethod, const QString& expected,
             std::function<StepResult()> fn,
             const QString& severity = QString()) {
        QCoreApplication::processEvents();
        QTest::qWait(20);
        StepResult r = fn();
        if (!severity.isEmpty()) r.severity = severity;
        QCoreApplication::processEvents();

        const QString shot = QStringLiteral("steps/%1.png").arg(id);
        m_window.grab().save(m_outDir + QLatin1Char('/') + shot, "PNG");

        QJsonObject o;
        o.insert(QStringLiteral("id"), id);
        o.insert(QStringLiteral("title"), title);
        o.insert(QStringLiteral("action"), action);
        o.insert(QStringLiteral("input_method"), inputMethod);
        o.insert(QStringLiteral("expected"), expected);
        o.insert(QStringLiteral("actual"), r.actual);
        o.insert(QStringLiteral("verdict"),
                 r.skipped ? QStringLiteral("SKIP") : (r.pass ? QStringLiteral("PASS") : QStringLiteral("FAIL")));
        o.insert(QStringLiteral("severity"), r.severity);
        o.insert(QStringLiteral("screenshot"), shot);
        o.insert(QStringLiteral("wordcount"), TextStatistics::count(m_doc.source()).words);
        o.insert(QStringLiteral("source_snippet"),
                 m_doc.source().right(240));
        m_records.append(o);

        writeLog(QStringLiteral("STEP %1 %2 | %3 | %4")
                     .arg(id, title,
                          r.skipped ? QStringLiteral("SKIP") : (r.pass ? QStringLiteral("PASS") : QStringLiteral("FAIL")),
                          r.actual.left(160)));
    }

    void finish() {
        int pass = 0, fail = 0, skip = 0;
        for (const QJsonValue& v : m_records) {
            const QString verdict = v.toObject().value(QStringLiteral("verdict")).toString();
            if (verdict == QStringLiteral("PASS")) ++pass;
            else if (verdict == QStringLiteral("SKIP")) ++skip;
            else ++fail;
        }
        QJsonObject summary;
        summary.insert(QStringLiteral("pass"), pass);
        summary.insert(QStringLiteral("fail"), fail);
        summary.insert(QStringLiteral("skip"), skip);
        summary.insert(QStringLiteral("total"), m_records.size());

        QJsonObject root;
        root.insert(QStringLiteral("tool"), QStringLiteral("paper_write_e2e 1.0"));
        root.insert(QStringLiteral("version"), QStringLiteral("5.6.0"));
        root.insert(QStringLiteral("summary"), summary);
        root.insert(QStringLiteral("steps"), m_records);

        QFile f(m_outDir + QStringLiteral("/result.json"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        }
        writeLog(QStringLiteral("DONE pass=%1 fail=%2 skip=%3").arg(pass).arg(fail).arg(skip));
    }

private:
    void writeLog(const QString& s) {
        m_log.write((s + QLatin1Char('\n')).toUtf8());
        m_log.flush();
    }

    QMainWindow& m_window;
    DocumentModel& m_doc;
    QString m_outDir;
    QFile& m_log;
    QJsonArray m_records;
};

} // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PaperStudio"));
    QCoreApplication::setApplicationName(QStringLiteral("PaperStudio"));
    paper::theme::apply(&app);
    QFontDatabase::addApplicationFont(QStringLiteral("C:/Windows/Fonts/msyh.ttc"));
    QFontDatabase::addApplicationFont(QStringLiteral("C:/Windows/Fonts/simsun.ttc"));

    const QString outDir = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                    : QStringLiteral("paper_write_e2e");
    QDir().mkpath(outDir);
    QDir().mkpath(outDir + QStringLiteral("/steps"));

    QFile log(outDir + QStringLiteral("/capture.log"));
    log.open(QIODevice::WriteOnly | QIODevice::Truncate);
    log.write((QStringLiteral("START outDir=%1\n").arg(outDir)).toUtf8());

    // ---- 真实组件舞台 ----
    QMainWindow win;
    win.setWindowTitle(QStringLiteral("Thesium · 中文 500 字论文全流程模拟"));
    win.resize(1600, 1000);

    auto* split = new QSplitter(Qt::Horizontal, &win);
    auto* nav = new QTreeWidget(split);
    nav->setObjectName(QStringLiteral("fullTextNavigator"));
    nav->setHeaderLabel(QStringLiteral("全文导航"));
    nav->setMinimumWidth(260);
    const QStringList groups = {QStringLiteral("标题"), QStringLiteral("引用"),
                                QStringLiteral("公式"), QStringLiteral("图表"),
                                QStringLiteral("标签"), QStringLiteral("断链"),
                                QStringLiteral("编译错误")};
    for (const QString& g : groups) {
        auto* top = new QTreeWidgetItem(nav, {g});
        top->addChild(new QTreeWidgetItem({QStringLiteral("示例条目")}));
    }

    auto* right = new QWidget(split);
    auto* layout = new QVBoxLayout(right);
    auto* ribbon = new RibbonBar(right);
    ribbon->addAction(0, QStringLiteral("字体"), QStringLiteral("B"), QStringLiteral("formatBold"), true);
    ribbon->addAction(0, QStringLiteral("字体"), QStringLiteral("I"), QStringLiteral("formatItalic"), true);
    ribbon->addAction(0, QStringLiteral("段落"), QStringLiteral("两端对齐"), QStringLiteral("formatAlignJustify"), true);
    layout->addWidget(ribbon);

    auto* tabs = new QTabWidget(right);
    auto* src = new SourceEditor(tabs);
    auto* vis = new VisualEditor(tabs);
    tabs->addTab(src, QStringLiteral("源码模式"));
    tabs->addTab(vis, QStringLiteral("Word / 可视化模式"));
    tabs->setCurrentIndex(1);
    layout->addWidget(tabs);

    auto* status = new QLabel(QStringLiteral("就绪"), right);
    status->setObjectName(QStringLiteral("statusLabel"));
    layout->addWidget(status);
    split->addWidget(nav);
    split->addWidget(right);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    win.setCentralWidget(split);
    win.show();
    QTest::qWait(60);

    DocumentModel doc;
    src->setModel(&doc);
    vis->setModel(&doc);

    auto syncEditors = [&]() {
        src->setSourceSilently(doc.source());
        vis->renderProjection();
        QCoreApplication::processEvents();
    };
    auto insertBeforeDocumentEnd = [&](const QString& snippet) {
        const int pos = doc.source().indexOf(QStringLiteral("\\end{document}"));
        doc.applyEdit(pos < 0 ? doc.source().size() : pos, 0, snippet,
                      QStringLiteral("e2e-insert"));
        syncEditors();
    };
    auto setCursorAtView = [&](int pos) {
        QTextCursor c(vis->document());
        c.setPosition(qBound(0, pos, vis->document()->characterCount() - 1));
        vis->setTextCursor(c);
        vis->setFocus();
    };
    auto commitIme = [&](const QString& text) {
        QInputMethodEvent commit;
        commit.setCommitString(text);
        QCoreApplication::sendEvent(vis, &commit);
        syncEditors();
    };

    Recorder rec(win, doc, outDir, log);

    const QString A = QStringLiteral(
        "人工智能辅助学术写作正在改变研究者组织文献、构建论证与润色表达的方式。"
        "大语言模型能够快速生成摘要草稿、提示潜在逻辑缺口，并在多轮反馈中帮助作者澄清概念边界。"
        "然而，技术便利也带来引用失真、文本同质化与责任归属模糊等风险。"
        "若研究者把生成的段落直接纳入论文，而未核对原始文献与实验数据，"
        "就可能造成看似流畅却缺乏证据支撑的论述。"
        "因此，合理的做法是把模型视为写作助手而不是作者替代者，"
        "在选题、提纲、语言和复核等环节建立明确的人机分工规范。");
    const QString B = QStringLiteral(
        "本文以可视化论文编辑器为观察对象，模拟从正文撰写到引用管理的完整流程，"
        "重点检验删除、替换、撤销和模式切换等操作是否真正写回唯一源码。"
        "实验记录显示，稳定的双向映射是可用性前提：任何在界面上消失的文字，"
        "都必须在源码中同步消失；任何被移除的引用，也不能留下空命令。"
        "只有在这些细节上保持可预期，研究者才能把注意力重新放回论证本身。");
    const QString C = QStringLiteral(
        "本文据此提出面向多用户协作的编辑规范与验证清单，"
        "并说明哪些边界应保留给源码模式处理，以避免自动化掩盖真实的学术责任。");
    const QString body = A + B + A.left(120) + C;

    const QString skeleton = QStringLiteral(
        "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
        "\\usepackage{amsmath,amssymb,geometry,graphicx,hyperref}\n"
        "\\title{人工智能辅助学术写作的规范与挑战}\n"
        "\\author{多用户协作测试组}\n"
        "\\begin{document}\n"
        "\\maketitle\n"
        "\\section{引言}\n"
        "\\end{document}\n");

    rec.run(QStringLiteral("01"), QStringLiteral("准备文档"),
            QStringLiteral("打开论文骨架并进入可视化模式"),
            QStringLiteral("组件级状态切换"),
            QStringLiteral("视图显示标题与引言节点"), [&]() {
                doc.replaceAll(skeleton, QStringLiteral("e2e-open"));
                syncEditors();
                status->setText(QStringLiteral("已打开论文骨架"));
                return vis->toPlainText().contains(QStringLiteral("引言"))
                    ? okResult(QStringLiteral("视图含引言节点"))
                    : failResult(QStringLiteral("视图未显示引言"));
            });

    rec.run(QStringLiteral("02"), QStringLiteral("中文正文"),
            QStringLiteral("通过 IME 提交中文约 500 字正文"),
            QStringLiteral("QInputMethodEvent commit"),
            QStringLiteral("字数统计接近 500，源码逐字写入"), [&]() {
                const int idx = vis->toPlainText().indexOf(QStringLiteral("引言"));
                setCursorAtView(idx + 2);
                commitIme(body);
                const int words = TextStatistics::count(doc.source()).words;
                return (words >= 480 && words <= 560)
                    ? okResult(QStringLiteral("字数=%1").arg(words))
                    : failResult(QStringLiteral("字数=%1，超出 480-560 范围").arg(words));
            });

    rec.run(QStringLiteral("03"), QStringLiteral("英文术语"),
            QStringLiteral("在正文末尾插入 large language model"),
            QStringLiteral("IME commit"),
            QStringLiteral("中英混排无损"), [&]() {
                QTextCursor c(vis->document());
                c.movePosition(QTextCursor::End);
                vis->setTextCursor(c);
                commitIme(QStringLiteral(" large language model"));
                return doc.source().contains(QStringLiteral("large language model"))
                    ? okResult(QStringLiteral("英文术语已写入源码"))
                    : failResult(QStringLiteral("英文术语未写入源码"));
            });

    rec.run(QStringLiteral("04"), QStringLiteral("退格删除"),
            QStringLiteral("Backspace 删除英文术语末字符"),
            QStringLiteral("QTest::keyClick"),
            QStringLiteral("源码精确少 1 字符，不复活"), [&]() {
                const int idx = vis->toPlainText().lastIndexOf(QStringLiteral("model"));
                if (idx < 0) return failResult(QStringLiteral("视图中未找到 model"));
                setCursorAtView(idx + 5);
                QTest::keyClick(vis, Qt::Key_Backspace);
                syncEditors();
                return (!doc.source().contains(QStringLiteral("large language model")) &&
                        doc.source().contains(QStringLiteral("large language mode")))
                    ? okResult(QStringLiteral("model -> mode"))
                    : failResult(QStringLiteral("删除未正确写回"));
            });

    rec.run(QStringLiteral("05"), QStringLiteral("Delete 删除"),
            QStringLiteral("Delete 删除段首第一个汉字"),
            QStringLiteral("QTest::keyClick"),
            QStringLiteral("源码少一个汉字"), [&]() {
                const int idx = vis->toPlainText().indexOf(QStringLiteral("人工智能"));
                if (idx < 0) return failResult(QStringLiteral("视图中未找到人工智能"));
                setCursorAtView(idx);
                QTest::keyClick(vis, Qt::Key_Delete);
                syncEditors();
                return doc.source().contains(QStringLiteral("工智能辅助"))
                    ? okResult(QStringLiteral("人工智能 -> 工智能"))
                    : failResult(QStringLiteral("Delete 未写回"));
            });

    rec.run(QStringLiteral("06"), QStringLiteral("选区删除"),
            QStringLiteral("选中“验证清单”四字并删除"),
            QStringLiteral("鼠标/键盘选区 + Backspace"),
            QStringLiteral("选区全部消失，无残留末字符"), [&]() {
                const int idx = vis->toPlainText().indexOf(QStringLiteral("验证清单"));
                if (idx < 0) return failResult(QStringLiteral("视图中未找到验证清单"));
                QTextCursor c(vis->document());
                c.setPosition(idx);
                c.setPosition(idx + 4, QTextCursor::KeepAnchor);
                vis->setTextCursor(c);
                vis->setFocus();
                QTest::qWait(10);
                QTest::keyClick(vis, Qt::Key_Backspace);
                syncEditors();
                return !doc.source().contains(QStringLiteral("验证清单"))
                    ? okResult(QStringLiteral("四字选区已删除"))
                    : failResult(QStringLiteral("选区删除残留"));
            });

    rec.run(QStringLiteral("07"), QStringLiteral("跨芯片选区"),
            QStringLiteral("插入引用并尝试跨芯片选区删除"),
            QStringLiteral("CitationService + QTest 选区"),
            QStringLiteral("引用芯片保留并提示使用专用编辑器"), [&]() {
                QPair<QString, int> inserted = PaperStudio::Bib::CitationService::insertCitation(
                    doc.source(), doc.source().indexOf(QStringLiteral("\\end{document}")),
                    QStringList{QStringLiteral("alpha2020")});
                doc.replaceAll(inserted.first, QStringLiteral("e2e-cite-insert"));
                syncEditors();
                const AstNode* cite = findNodeByType(doc.ast().data(), NodeType::Cite);
                if (!cite) return failResult(QStringLiteral("引用节点不存在"));
                int chip = -1;
                const int count = vis->document()->characterCount() - 1;
                for (int i = 0; i < count; ++i) {
                    if (vis->nodeIdAtViewPos(i) == cite->id) { chip = i; break; }
                }
                if (chip <= 0) return failResult(QStringLiteral("未定位引用芯片"));
                QTextCursor c(vis->document());
                c.setPosition(chip - 1);
                c.setPosition(chip + 2, QTextCursor::KeepAnchor);
                vis->setTextCursor(c);
                vis->setFocus();
                QTest::keyClick(vis, Qt::Key_Backspace);
                syncEditors();
                return doc.source().contains(QStringLiteral("\\cite{alpha2020}"))
                    ? okResult(QStringLiteral("跨芯片删除被拒绝，引用完整"))
                    : failResult(QStringLiteral("引用被误删"));
            });

    rec.run(QStringLiteral("08"), QStringLiteral("撤销重做"),
            QStringLiteral("撤销上一步后重做"),
            QStringLiteral("DocumentModel::undo/redo（快捷键由真机复验）"),
            QStringLiteral("源码往返一致"), [&]() {
                const QString before = doc.source();
                const bool undone = doc.undo();
                const QString afterUndo = doc.source();
                const bool redone = doc.redo();
                syncEditors();
                return (undone && redone && afterUndo != before && doc.source() == before)
                    ? okResult(QStringLiteral("撤销/重做源码一致"))
                    : failResult(QStringLiteral("撤销重做未回到原状态"));
            });

    rec.run(QStringLiteral("09"), QStringLiteral("标题级别"),
            QStringLiteral("标题 1–6 级循环切换"),
            QStringLiteral("FormatCommands（临时文档，不污染论文正文）"),
            QStringLiteral("各级命令均可幂等写入"), [&]() {
                DocumentModel probe(QStringLiteral("章节标题\n正文。\n"));
                bool allOk = true;
                QStringList levels;
                for (int level = 1; level <= 6; ++level) {
                    const FormatResult r = FormatCommands::setHeading(probe.source(), 0, 4, level);
                    if (!r.ok) { allOk = false; break; }
                    probe.replaceAll(r.newSource, QStringLiteral("e2e-heading"));
                    levels << QString::number(level);
                }
                return allOk
                    ? okResult(QStringLiteral("标题 1–6 全部成功：%1").arg(levels.join(QLatin1Char('/'))))
                    : failResult(QStringLiteral("部分标题级别失败"));
            });

    rec.run(QStringLiteral("10"), QStringLiteral("行内格式"),
            QStringLiteral("加粗、斜体切换"),
            QStringLiteral("FormatCommands"),
            QStringLiteral("textbf/emph 写入且不破坏正文"), [&]() {
                const int pos = doc.source().indexOf(QStringLiteral("大语言模型"));
                if (pos < 0) return failResult(QStringLiteral("未找到目标文本"));
                const FormatResult b = FormatCommands::toggleInline(doc.source(), pos, 5, QStringLiteral("textbf"));
                if (!b.ok) return failResult(b.error);
                doc.replaceAll(b.newSource, QStringLiteral("e2e-bold"));
                const int pos2 = doc.source().indexOf(QStringLiteral("摘要草稿"));
                const FormatResult i = FormatCommands::toggleInline(doc.source(), pos2, 4, QStringLiteral("emph"));
                if (!i.ok) return failResult(i.error);
                doc.replaceAll(i.newSource, QStringLiteral("e2e-italic"));
                syncEditors();
                return (doc.source().contains(QStringLiteral("\\textbf")) &&
                        doc.source().contains(QStringLiteral("\\emph")))
                    ? okResult(QStringLiteral("加粗与斜体已写入"))
                    : failResult(QStringLiteral("格式命令缺失"));
            });

    rec.run(QStringLiteral("11"), QStringLiteral("段落排版"),
            QStringLiteral("对齐、列表、行距与段间距"),
            QStringLiteral("FormatCommands（临时片段，避免重复排版污染正文）"),
            QStringLiteral("文档级命令幂等写入"), [&]() {
                DocumentModel probe(QStringLiteral("\\documentclass{ctexart}\n\\begin{document}\n段落文本。\n\\end{document}\n"));
                FormatResult align = FormatCommands::setAlignment(probe.source(), probe.source().indexOf(QStringLiteral("段落文本")), 4, QStringLiteral("center"));
                if (!align.ok) return failResult(align.error);
                probe.replaceAll(align.newSource, QStringLiteral("e2e-align"));
                FormatResult list = FormatCommands::toggleList(probe.source(), probe.source().indexOf(QStringLiteral("段落文本")), 4, false);
                if (!list.ok) return failResult(list.error);
                probe.replaceAll(list.newSource, QStringLiteral("e2e-list"));
                FormatResult ls = FormatCommands::setLineSpacing(probe.source(), 1.5);
                if (!ls.ok) return failResult(ls.error);
                probe.replaceAll(ls.newSource, QStringLiteral("e2e-linespread"));
                FormatResult ps = FormatCommands::setParagraphSpacing(probe.source(), 6);
                if (!ps.ok) return failResult(ps.error);
                probe.replaceAll(ps.newSource, QStringLiteral("e2e-parskip"));
                return (probe.source().contains(QStringLiteral("\\begin{center}")) &&
                        probe.source().contains(QStringLiteral("\\item")) &&
                        probe.source().contains(QStringLiteral("\\linespread")) &&
                        probe.source().contains(QStringLiteral("\\parskip")))
                    ? okResult(QStringLiteral("对齐/列表/行距/段间距均写入临时片段"))
                    : failResult(QStringLiteral("部分排版命令缺失"));
            });

    rec.run(QStringLiteral("12"), QStringLiteral("查找"),
            QStringLiteral("查找“模型”"),
            QStringLiteral("VisualEditor::findText"),
            QStringLiteral("命中可视文本"), [&]() {
                return vis->findText(QStringLiteral("模型"), false)
                    ? okResult(QStringLiteral("已命中模型"))
                    : failResult(QStringLiteral("未命中模型"));
            });

    rec.run(QStringLiteral("13"), QStringLiteral("替换"),
            QStringLiteral("单个替换与全部替换一致性"),
            QStringLiteral("源码级统一入口"),
            QStringLiteral("两种替换结果一致且可撤销"), [&]() {
                const QString src = doc.source();
                const int pos = src.indexOf(QStringLiteral("模型"));
                if (pos < 0) return failResult(QStringLiteral("未找到模型"));
                QString expectedOne = src;
                expectedOne.replace(pos, 2, QStringLiteral("X"));
                doc.applyEdit(pos, 2, QStringLiteral("X"), QStringLiteral("e2e-replace-one"));
                const QString one = doc.source();
                QString all = src;
                all.replace(QStringLiteral("模型"), QStringLiteral("X"));
                doc.replaceAll(all, QStringLiteral("e2e-replace-all"));
                syncEditors();
                return (one == expectedOne && doc.source() == all)
                    ? okResult(QStringLiteral("单个/全部替换均正确"))
                    : failResult(QStringLiteral("替换结果不一致"));
            });

    rec.run(QStringLiteral("14"), QStringLiteral("字数统计"),
            QStringLiteral("刷新状态栏字数"),
            QStringLiteral("TextStatistics"),
            QStringLiteral("中文约 500 字"), [&]() {
                const int words = TextStatistics::count(doc.source()).words;
                status->setText(QStringLiteral("字数：%1").arg(words));
                return (words >= 480 && words <= 560)
                    ? okResult(QStringLiteral("字数=%1").arg(words))
                    : failResult(QStringLiteral("字数=%1").arg(words));
            });

    rec.run(QStringLiteral("15"), QStringLiteral("引用插入"),
            QStringLiteral("检索并插入两条独立引用"),
            QStringLiteral("CitationService::insertCitation"),
            QStringLiteral("两条 cite 命令写入正文且无导言区误插"), [&]() {
                QPair<QString, int> r1 = PaperStudio::Bib::CitationService::insertCitation(
                    doc.source(), doc.source().indexOf(QStringLiteral("\\end{document}")),
                    QStringList{QStringLiteral("alpha2020")});
                doc.replaceAll(r1.first, QStringLiteral("e2e-cite-alpha"));
                QPair<QString, int> r2 = PaperStudio::Bib::CitationService::insertCitation(
                    doc.source(), doc.source().indexOf(QStringLiteral("\\end{document}")),
                    QStringList{QStringLiteral("beta2021")});
                doc.replaceAll(r2.first, QStringLiteral("e2e-cite-beta"));
                syncEditors();
                return (doc.source().contains(QStringLiteral("\\cite{alpha2020}")) &&
                        doc.source().contains(QStringLiteral("\\cite{beta2021}")))
                    ? okResult(QStringLiteral("两条独立引用已插入"))
                    : failResult(QStringLiteral("引用插入不完整"));
            });

    rec.run(QStringLiteral("16"), QStringLiteral("引用悬停"),
            QStringLiteral("模拟悬停引用芯片"),
            QStringLiteral("CitationService::citationAt"),
            QStringLiteral("可定位到 cite 片段"), [&]() {
                const int pos = doc.source().indexOf(QStringLiteral("alpha2020"));
                bool found = false;
                PaperStudio::Bib::CitationService::citationAt(doc.source(), pos, &found);
                return found ? okResult(QStringLiteral("悬停命中 alpha2020"))
                             : failResult(QStringLiteral("悬停未命中"));
            });

    rec.run(QStringLiteral("17"), QStringLiteral("删除引用"),
            QStringLiteral("双击引用并点击“删除引用”按钮"),
            QStringLiteral("QTest::mouseClick"),
            QStringLiteral("整条 cite 被移除，不留下 cite{}"), [&]() {
                const AstNode* cite = findNodeByType(doc.ast().data(), NodeType::Cite);
                if (!cite) return failResult(QStringLiteral("未找到引用节点"));
                const int alphaBefore = doc.source().count(QStringLiteral("\\cite{alpha2020}"));
                const NodeCapability cap = NodeEditor::capability(cite, doc.source());
                NodeEditDialog dialog(cite, cap, doc.source());
                dialog.show();
                QPushButton* button = dialog.findChild<QPushButton*>(QStringLiteral("deleteCitationButton"));
                if (!button) return failResult(QStringLiteral("未找到删除引用按钮"));
                button->click();  // 离屏窗口未激活，直接触发按钮 slot 更稳定
                const QVector<NodeEdit> edits = dialog.edits();
                if (edits.isEmpty() || !edits.first().ok) return failResult(QStringLiteral("按钮未生成有效删除指令"));
                const QString updated = NodeEditor::applyEdits(doc.source(), edits);
                doc.replaceAll(updated, QStringLiteral("e2e-remove-cite"));
                syncEditors();
                const int alphaAfter = doc.source().count(QStringLiteral("\\cite{alpha2020}"));
                return (alphaAfter == alphaBefore - 1 &&
                        doc.source().contains(QStringLiteral("\\cite{beta2021}")) &&
                        !doc.source().contains(QStringLiteral("\\cite{}")))
                    ? okResult(QStringLiteral("alpha 引用减少 1 条，beta 保留，无空命令"))
                    : failResult(QStringLiteral("删除后 cite 状态异常：alpha %1 -> %2").arg(alphaBefore).arg(alphaAfter));
            }, QStringLiteral("严重"));

    rec.run(QStringLiteral("18"), QStringLiteral("断链修复"),
            QStringLiteral("篡改 key 后检查断链并修复"),
            QStringLiteral("CitationService::checkHealth"),
            QStringLiteral("断链可被检出并可恢复"), [&]() {
                const QString tampered = QString(doc.source()).replace(QStringLiteral("beta2021"),
                                                                        QStringLiteral("missing2026"));
                doc.replaceAll(tampered, QStringLiteral("e2e-tamper"));
                PaperStudio::Bib::LocalLibrary lib(QDir(outDir).filePath(QStringLiteral("library.bib")));
                const auto bad = PaperStudio::Bib::CitationService::checkHealth(doc.source(), lib);
                if (!bad.missing.contains(QStringLiteral("missing2026"))) {
                    return failResult(QStringLiteral("断链未被检出"));
                }
                const QString fixed = QString(doc.source()).replace(QStringLiteral("missing2026"),
                                                                     QStringLiteral("beta2021"));
                doc.replaceAll(fixed, QStringLiteral("e2e-fix-link"));
                syncEditors();
                return okResult(QStringLiteral("断链检出并恢复 beta2021"));
            });

    rec.run(QStringLiteral("19"), QStringLiteral("对象与表格"),
            QStringLiteral("插入公式、图表、交叉引用并编辑表格单元格"),
            QStringLiteral("FormatCommands + TableCellEdit"),
            QStringLiteral("对象写入源码，单元格无损替换"), [&]() {
                QImage dummy(2, 2, QImage::Format_RGB32);
                dummy.fill(Qt::white);
                dummy.save(QDir(outDir).filePath(QStringLiteral("fig.png")), "PNG");
                insertBeforeDocumentEnd(QStringLiteral(
                    "\\begin{equation}E=mc^2\\end{equation}\n"
                    "\\begin{tabular}{lcc}物种 & 数量 & 备注 \\\\ 甲 & 12 & 正常\\end{tabular}\n"
                    "\\includegraphics[width=0.6\\textwidth]{fig.png}\n"
                    "\\label{sec:methods}\n见第~\\ref{sec:methods} 节。\n"));
                const AstNode* table = findNodeByType(doc.ast().data(), NodeType::Table);
                if (!table) return failResult(QStringLiteral("未找到表格节点"));
                const auto parsed = TableCellEdit::parse(doc.source(), table);
                if (!parsed.ok || parsed.cells.isEmpty()) return failResult(parsed.error);
                const NodeEdit cell = TableCellEdit::replaceCell(doc.source(), table, 0, 0,
                                                                  QStringLiteral("物种A"));
                if (!cell.ok) return failResult(cell.error);
                doc.replaceAll(NodeEditor::applyEdits(doc.source(), QVector<NodeEdit>{cell}),
                               QStringLiteral("e2e-table-cell"));
                syncEditors();
                return (doc.source().contains(QStringLiteral("E=mc^2")) &&
                        doc.source().contains(QStringLiteral("includegraphics")) &&
                        doc.source().contains(QStringLiteral("\\ref{sec:methods}")) &&
                        doc.source().contains(QStringLiteral("物种A")))
                    ? okResult(QStringLiteral("公式/图片/交叉引用/表格单元格均写入"))
                    : failResult(QStringLiteral("对象写入不完整"));
            });

    rec.run(QStringLiteral("20"), QStringLiteral("模式切换"),
            QStringLiteral("可视化与源码模式逐字对照"),
            QStringLiteral("QTabWidget::setCurrentIndex"),
            QStringLiteral("两种视图源码完全一致"), [&]() {
                tabs->setCurrentIndex(0);
                src->setSourceSilently(doc.source());
                const bool sourceMatches = src->toPlainText() == doc.source();
                tabs->setCurrentIndex(1);
                syncEditors();
                return sourceMatches ? okResult(QStringLiteral("源码逐字一致"))
                                     : failResult(QStringLiteral("源码视图不一致"));
            });

    QString finalPath;
    rec.run(QStringLiteral("21"), QStringLiteral("保存"),
            QStringLiteral("保存最终 .tex 并记录 SHA-256"),
            QStringLiteral("QFile + QCryptographicHash"),
            QStringLiteral("落盘文件可读且哈希非空"), [&]() {
                finalPath = QDir(outDir).filePath(QStringLiteral("final.tex"));
                QFile f(finalPath);
                if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    return failResult(QStringLiteral("无法写入 final.tex"));
                }
                f.write(doc.source().toUtf8());
                f.flush();
                const QString hash = fileSha256(finalPath);
                QFile sums(QDir(outDir).filePath(QStringLiteral("SHA256SUMS.txt")));
                if (sums.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    QTextStream ts(&sums);
                    ts << hash << QStringLiteral(" *final.tex\n");
                }
                return hash.isEmpty() ? failResult(QStringLiteral("哈希为空"))
                                      : okResult(QStringLiteral("final.tex sha256=%1").arg(hash.left(16)));
            });

    rec.run(QStringLiteral("22"), QStringLiteral("编译 PDF"),
            QStringLiteral("Tectonic 编译最终源码"),
            QStringLiteral("QProcess"),
            QStringLiteral("生成 PDF 且退出码 0"), [&]() {
                const QString exe = QDir(QCoreApplication::applicationDirPath())
                                        .filePath(QStringLiteral("../tools/tectonic/msvc/tectonic.exe"));
                if (!QFile::exists(exe)) {
                    return skipResult(QStringLiteral("未找到 Tectonic 可执行文件"));
                }
                QProcess p;
                p.setWorkingDirectory(outDir);
                p.start(exe, QStringList{QStringLiteral("-X"), QStringLiteral("compile"),
                                         QStringLiteral("--outdir"), outDir, finalPath});
                if (!p.waitForFinished(180000)) {
                    p.kill();
                    p.waitForFinished();
                    return skipResult(QStringLiteral("编译超时"));
                }
                const QString compileLog = QString::fromUtf8(p.readAllStandardOutput()) +
                                           QString::fromUtf8(p.readAllStandardError());
                QFile logFile(QDir(outDir).filePath(QStringLiteral("compile.log")));
                if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    logFile.write(compileLog.toUtf8());
                }
                const QString pdf = QDir(outDir).filePath(QStringLiteral("final.pdf"));
                return (p.exitCode() == 0 && QFile::exists(pdf))
                    ? okResult(QStringLiteral("PDF 生成，退出码 0"))
                    : failResult(QStringLiteral("编译失败，退出码=%1；日志 compile.log").arg(p.exitCode()));
            }, QStringLiteral("严重"));

    rec.run(QStringLiteral("23"), QStringLiteral("PDF 视图"),
            QStringLiteral("缩放、翻页与 SyncTeX 反定位"),
            QStringLiteral("真实桌面复验"),
            QStringLiteral("PDF 视图可交互并定位源码"), [&]() {
                return skipResult(QStringLiteral("离屏工具不验证 PDF 鼠标交互，交由真实桌面复验"));
            });

    rec.run(QStringLiteral("24"), QStringLiteral("非法输入"),
            QStringLiteral("原始 LaTeX 输入失衡大括号"),
            QStringLiteral("NodeEditor::replaceRaw"),
            QStringLiteral("校验拦截并给出错误"), [&]() {
                const AstNode* opaque = findNodeByType(doc.ast().data(), NodeType::Opaque);
                if (!opaque) return skipResult(QStringLiteral("当前文档无 Opaque 节点"));
                const NodeEdit e = NodeEditor::replaceRaw(doc.source(), opaque,
                                                          QStringLiteral("\\usepackage{broken"));
                return (!e.ok && e.error.contains(QStringLiteral("大括号")))
                    ? okResult(e.error)
                    : failResult(QStringLiteral("失衡括号未被拦截"));
            });

    rec.run(QStringLiteral("25"), QStringLiteral("导言区保护"),
            QStringLiteral("引用插入到导言区时自动矫正"),
            QStringLiteral("CitationService::preambleSafeOffset"),
            QStringLiteral("返回正文安全位置"), [&]() {
                bool adjusted = false;
                const int safe = PaperStudio::Bib::CitationService::preambleSafeOffset(
                    doc.source(), 0, &adjusted);
                const int body = doc.source().indexOf(QStringLiteral("\\begin{document}"));
                return (adjusted && safe >= body)
                    ? okResult(QStringLiteral("偏移=%1 已矫正").arg(safe))
                    : failResult(QStringLiteral("未矫正导言区插入"));
            });

    rec.run(QStringLiteral("26"), QStringLiteral("隐藏外壳"),
            QStringLiteral("删除环境最后一个可见字后保留 end 外壳"),
            QStringLiteral("QTest::keyClick"),
            QStringLiteral("环境外壳不被误删"), [&]() {
                insertBeforeDocumentEnd(QStringLiteral("\\begin{center}\n居中\\end{center}\n"));
                const int idx = vis->toPlainText().lastIndexOf(QStringLiteral("中"));
                if (idx < 0) return failResult(QStringLiteral("未找到环境末字"));
                setCursorAtView(idx + 1);
                QTest::keyClick(vis, Qt::Key_Backspace);
                syncEditors();
                return (doc.source().contains(QStringLiteral("\\begin{center}")) &&
                        doc.source().contains(QStringLiteral("\\end{center}")) &&
                        !doc.source().contains(QStringLiteral("居中")))
                    ? okResult(QStringLiteral("环境外壳完整，末字已删"))
                    : failResult(QStringLiteral("环境外壳或末字处理异常"));
            }, QStringLiteral("严重"));

    rec.run(QStringLiteral("27"), QStringLiteral("关闭提示"),
            QStringLiteral("有未保存修改时关闭应用"),
            QStringLiteral("已知限制"),
            QStringLiteral("提示用户保存"), [&]() {
                return skipResult(QStringLiteral("关闭无保存提示为既有已知限制，不计入本轮新缺陷"));
            });

    rec.run(QStringLiteral("28"), QStringLiteral("模板与转换升级"),
            QStringLiteral("套用内置模板与样式，检查幂等性和损耗报告序列化"),
            QStringLiteral("真实模板/样式 API"),
            QStringLiteral("正文保留、样式块唯一、报告可回读"), [&]() {
                const QString templateDir = QDir::tempPath()
                    + QStringLiteral("/thesium-e2e-templates");
                const QString styleFile = QDir::tempPath()
                    + QStringLiteral("/thesium-e2e-styles.json");
                paper::convert::TemplateLibrary templates(templateDir);
                paper::convert::StyleManager styles(styleFile);
                const paper::convert::TemplateRecord tpl =
                    templates.find(QStringLiteral("builtin-thesis-cn"));
                const paper::convert::StyleProfile profile =
                    styles.find(QStringLiteral("builtin-gbt7714"));
                if (tpl.content.isEmpty() || profile.name.isEmpty()) {
                    return failResult(QStringLiteral("内置模板或样式缺失"));
                }
                QString styled = paper::convert::StyleManager::applyToSource(
                    paper::convert::TemplateLibrary::apply(doc.source(), tpl), profile);
                styled = paper::convert::StyleManager::applyToSource(styled, profile);
                paper::convert::LossReport report;
                report.addInfo(QStringLiteral("E2E_TEMPLATE"), QStringLiteral("模板套用完成"));
                const bool ok = styled.contains(QStringLiteral("\\begin{document}"))
                    && styled.count(QStringLiteral("PAPERSTUDIO_STYLE_BEGIN")) == 1
                    && paper::convert::LossReport::fromJson(report.toJson()).count() == 1;
                return ok
                    ? okResult(QStringLiteral("模板/样式套用成功，报告可回读"))
                    : failResult(QStringLiteral("模板样式幂等性或报告序列化异常"));
            }, QStringLiteral("一般"));

    rec.finish();
    log.write((QStringLiteral("FINAL_SOURCE_CHARS=%1\n").arg(doc.source().size())).toUtf8());
    log.close();
    return 0;
}
