#include "CommandWizardDialog.h"

#include "MathAst.h"
#include "Theme.h"
#include "WizardData.h"
#include "XlsxReader.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QPushButton>
#include <QFile>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextCursor>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace paper {
namespace {

constexpr int kTabTable = 0;
constexpr int kTabImage = 1;
constexpr int kTabFormula = 2;
constexpr int kTabCite = 3;

bool looksLikeCiteKeys(const QString& text) {
    const QStringList parts = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.isEmpty()) return false;
    for (const QString& part : parts) {
        const QString key = part.trimmed();
        if (key.isEmpty()) return false;
        for (QChar ch : key) {
            if (!ch.isLetterOrNumber() && ch != QLatin1Char('_')
                && ch != QLatin1Char(':') && ch != QLatin1Char('-')) return false;
        }
    }
    return true;
}

} // namespace

CommandWizardDialog::CommandWizardDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("commandWizardDialog"));
    setWindowTitle(QStringLiteral("命令向导"));
    resize(1024, 720);
    buildUi();
}

void CommandWizardDialog::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(12);

    auto* head = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("命令向导"), this);
    title->setObjectName(QStringLiteral("wizardTitle"));
    auto* sub = new QLabel(QStringLiteral("表格 / 图片 / 公式 / 引用 · 导入后生成 LaTeX"), this);
    sub->setObjectName(QStringLiteral("wizardSubtitle"));
    head->addWidget(title);
    head->addSpacing(12);
    head->addWidget(sub);
    head->addStretch(1);
    root->addLayout(head);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("wizardTabs"));
    buildTableTab();
    buildImageTab();
    buildFormulaTab();
    buildCiteTab();
    root->addWidget(m_tabs, 1);

    auto* foot = new QHBoxLayout();
    m_status = new QLabel(QStringLiteral("准备就绪"), this);
    m_status->setObjectName(QStringLiteral("wizardStatus"));
    foot->addWidget(m_status, 1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), this);
    auto* insert = new QPushButton(QStringLiteral("插入到光标处"), this);
    insert->setObjectName(QStringLiteral("wizardInsert"));
    insert->setDefault(true);
    foot->addWidget(cancel);
    foot->addWidget(insert);
    root->addLayout(foot);

    // 兼容旧接口：保留同名控件，新时期通过信号同步语义
    m_type = new QComboBox(this);
    m_type->setObjectName(QStringLiteral("wizardType"));
    m_type->addItems({QStringLiteral("表格"), QStringLiteral("图片"),
                      QStringLiteral("公式"), QStringLiteral("引用")});
    m_argument = new QLineEdit(this);
    m_argument->setObjectName(QStringLiteral("wizardArgument"));
    m_argument->setVisible(false);
    m_rows = new QSpinBox(this);
    m_rows->setObjectName(QStringLiteral("wizardRows"));
    m_rows->setRange(1, 20);
    m_rows->setValue(3);
    m_rows->setVisible(false);
    m_cols = new QSpinBox(this);
    m_cols->setObjectName(QStringLiteral("wizardCols"));
    m_cols->setRange(1, 10);
    m_cols->setValue(3);
    m_cols->setVisible(false);
    m_type->setVisible(false);

    connect(m_tabs, &QTabWidget::currentChanged, this, &CommandWizardDialog::onTypeChanged);
    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CommandWizardDialog::onTypeChanged);
    connect(m_argument, &QLineEdit::textChanged, this, &CommandWizardDialog::regenerate);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(insert, &QPushButton::clicked, this, &QDialog::accept);

    regenerate();
}

void CommandWizardDialog::buildTableTab() {
    auto* pane = new QWidget(m_tabs);
    pane->setObjectName(QStringLiteral("wizardPaneTable"));
    auto* grid = new QHBoxLayout(pane);
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setSpacing(16);

    auto* left = new QVBoxLayout();
    auto* pick = new QPushButton(QStringLiteral("从电脑选择表格文件 …"), pane);
    pick->setObjectName(QStringLiteral("wizardTablePick"));
    left->addWidget(pick);

    m_tableInfo = new QLabel(QStringLiteral("支持 CSV / TSV / Excel；首行按表头处理"), pane);
    m_tableInfo->setObjectName(QStringLiteral("wizardResultLine"));
    m_tableInfo->setWordWrap(true);
    left->addWidget(m_tableInfo);

    m_tablePreview = new QTableWidget(pane);
    m_tablePreview->setObjectName(QStringLiteral("wizardTablePreview"));
    m_tablePreview->setAlternatingRowColors(true);
    m_tablePreview->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_tablePreview->setMinimumHeight(180);
    left->addWidget(m_tablePreview, 1);

    m_paste = new QPlainTextEdit(pane);
    m_paste->setObjectName(QStringLiteral("wizardPaste"));
    m_paste->setPlaceholderText(QStringLiteral("或从 Excel 复制表格粘贴到这里（Tab 分隔）"));
    m_paste->setMaximumHeight(80);
    left->addWidget(m_paste);

    auto* opts = new QFormLayout();
    m_tableCaption = new QLineEdit(QStringLiteral("研究方法与样本分布"), pane);
    m_tableLabel = new QLineEdit(QStringLiteral("tab:data"), pane);
    m_tableAlign = new QComboBox(pane);
    m_tableAlign->addItems({QStringLiteral("左对齐"), QStringLiteral("居中"), QStringLiteral("右对齐")});
    m_tableAlign->setCurrentIndex(1);
    opts->addRow(QStringLiteral("表格标题"), m_tableCaption);
    opts->addRow(QStringLiteral("交叉引用键"), m_tableLabel);
    opts->addRow(QStringLiteral("列对齐"), m_tableAlign);
    m_tableHeader = new QCheckBox(QStringLiteral("首行为表头"), pane);
    m_tableHeader->setChecked(true);
    m_booktabs = new QCheckBox(QStringLiteral("三线表 booktabs"), pane);
    m_booktabs->setChecked(true);
    m_tableScale = new QCheckBox(QStringLiteral("缩放至页宽"), pane);
    auto* checks = new QHBoxLayout();
    checks->addWidget(m_tableHeader);
    checks->addWidget(m_booktabs);
    checks->addWidget(m_tableScale);
    checks->addStretch(1);
    left->addLayout(checks);
    left->addLayout(opts);
    grid->addLayout(left, 3);

    auto* right = new QVBoxLayout();
    auto* codeHead = new QHBoxLayout();
    codeHead->addWidget(new QLabel(QStringLiteral("生成的 LaTeX"), pane));
    codeHead->addStretch(1);
    auto* convert = new QPushButton(QStringLiteral("转换为 LaTeX"), pane);
    convert->setObjectName(QStringLiteral("wizardTableConvert"));
    auto* copy = new QPushButton(QStringLiteral("复制"), pane);
    codeHead->addWidget(convert);
    codeHead->addWidget(copy);
    right->addLayout(codeHead);
    m_tableCode = new QPlainTextEdit(pane);
    m_tableCode->setObjectName(QStringLiteral("wizardTableCode"));
    m_tableCode->setReadOnly(true);
    m_tableCode->setMinimumHeight(280);
    right->addWidget(m_tableCode, 1);
    auto* note = new QLabel(QStringLiteral("表格内容写入源码；移动 .tex 时不会失效。"), pane);
    note->setWordWrap(true);
    note->setObjectName(QStringLiteral("wizardNote"));
    right->addWidget(note);
    grid->addLayout(right, 2);

    m_tabs->addTab(pane, QStringLiteral("表格"));

    connect(pick, &QPushButton::clicked, this, &CommandWizardDialog::chooseTableFile);
    connect(m_paste, &QPlainTextEdit::textChanged, this, &CommandWizardDialog::onTablePasteChanged);
    connect(m_tableHeader, &QCheckBox::toggled, this, &CommandWizardDialog::onTableOptionChanged);
    connect(m_booktabs, &QCheckBox::toggled, this, &CommandWizardDialog::onTableOptionChanged);
    connect(m_tableScale, &QCheckBox::toggled, this, &CommandWizardDialog::onTableOptionChanged);
    connect(m_tableAlign, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CommandWizardDialog::onTableOptionChanged);
    connect(convert, &QPushButton::clicked, this, &CommandWizardDialog::applyTable);
    connect(copy, &QPushButton::clicked, this, &CommandWizardDialog::copyLatex);
}

void CommandWizardDialog::buildImageTab() {
    auto* pane = new QWidget(m_tabs);
    pane->setObjectName(QStringLiteral("wizardPaneImage"));
    auto* grid = new QHBoxLayout(pane);
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setSpacing(16);

    auto* left = new QVBoxLayout();
    auto* pick = new QPushButton(QStringLiteral("从电脑选择图片文件 …"), pane);
    pick->setObjectName(QStringLiteral("wizardImagePick"));
    left->addWidget(pick);

    m_imageInfo = new QLabel(QStringLiteral("支持 PNG / JPG / PDF；自动识别相对路径与像素尺寸"), pane);
    m_imageInfo->setObjectName(QStringLiteral("wizardResultLine"));
    m_imageInfo->setWordWrap(true);
    left->addWidget(m_imageInfo);

    m_imagePreview = new QLabel(QStringLiteral("尚未选择图片"), pane);
    m_imagePreview->setObjectName(QStringLiteral("wizardImagePreview"));
    m_imagePreview->setAlignment(Qt::AlignCenter);
    m_imagePreview->setMinimumHeight(220);
    m_imagePreview->setScaledContents(false);
    left->addWidget(m_imagePreview, 1);

    auto* opts = new QFormLayout();
    m_imageWidth = new QLineEdit(QStringLiteral("0.8\\linewidth"), pane);
    m_imageCaption = new QLineEdit(QStringLiteral("图片标题"), pane);
    m_imageLabel = new QLineEdit(QStringLiteral("fig:image"), pane);
    opts->addRow(QStringLiteral("显示宽度"), m_imageWidth);
    opts->addRow(QStringLiteral("图片标题"), m_imageCaption);
    opts->addRow(QStringLiteral("交叉引用键"), m_imageLabel);
    left->addLayout(opts);
    m_imageCentered = new QCheckBox(QStringLiteral("居中"), pane);
    m_imageCentered->setChecked(true);
    m_imageFloat = new QCheckBox(QStringLiteral("浮动定位 [htbp]"), pane);
    m_imageFloat->setChecked(true);
    auto* checks = new QHBoxLayout();
    checks->addWidget(m_imageCentered);
    checks->addWidget(m_imageFloat);
    checks->addStretch(1);
    left->addLayout(checks);
    grid->addLayout(left, 3);

    auto* right = new QVBoxLayout();
    auto* codeHead = new QHBoxLayout();
    codeHead->addWidget(new QLabel(QStringLiteral("生成的 LaTeX"), pane));
    codeHead->addStretch(1);
    auto* convert = new QPushButton(QStringLiteral("转换为 LaTeX"), pane);
    convert->setObjectName(QStringLiteral("wizardImageConvert"));
    auto* copy = new QPushButton(QStringLiteral("复制"), pane);
    codeHead->addWidget(convert);
    codeHead->addWidget(copy);
    right->addLayout(codeHead);
    m_imageCode = new QPlainTextEdit(pane);
    m_imageCode->setObjectName(QStringLiteral("wizardImageCode"));
    m_imageCode->setReadOnly(true);
    right->addWidget(m_imageCode, 1);
    auto* note = new QLabel(QStringLiteral("图片建议置于 figs/ 目录并使用英文文件名。"), pane);
    note->setObjectName(QStringLiteral("wizardNote"));
    note->setWordWrap(true);
    right->addWidget(note);
    grid->addLayout(right, 2);
    m_tabs->addTab(pane, QStringLiteral("图片"));

    connect(pick, &QPushButton::clicked, this, &CommandWizardDialog::chooseImageFile);
    connect(m_imageWidth, &QLineEdit::textChanged, this, &CommandWizardDialog::onImageOptionChanged);
    connect(m_imageCaption, &QLineEdit::textChanged, this, &CommandWizardDialog::onImageOptionChanged);
    connect(m_imageLabel, &QLineEdit::textChanged, this, &CommandWizardDialog::onImageOptionChanged);
    connect(m_imageCentered, &QCheckBox::toggled, this, &CommandWizardDialog::onImageOptionChanged);
    connect(m_imageFloat, &QCheckBox::toggled, this, &CommandWizardDialog::onImageOptionChanged);
    connect(convert, &QPushButton::clicked, this, &CommandWizardDialog::applyImage);
    connect(copy, &QPushButton::clicked, this, &CommandWizardDialog::copyLatex);
}

void CommandWizardDialog::buildFormulaTab() {
    auto* pane = new QWidget(m_tabs);
    pane->setObjectName(QStringLiteral("wizardPaneFormula"));
    auto* root = new QVBoxLayout(pane);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto* templ = new QLabel(QStringLiteral("结构模板"), pane);
    templ->setObjectName(QStringLiteral("wizardSectionTitle"));
    root->addWidget(templ);

    struct Tpl { const char* label; const char* latex; };
    const Tpl templates[] = {
        {"分式", "\\frac{#0}{#0}"}, {"根式", "\\sqrt{#0}"}, {"上标", "^{#0}"},
        {"下标", "_{#0}"}, {"积分", "\\int_{#0}^{#0} #0"}, {"求和", "\\sum_{#0}^{#0} #0"},
        {"极限", "\\lim_{#0 \\to #0}"},
        {"矩阵", "\\begin{pmatrix} #0 & #0 \\\\ #0 & #0 \\end{pmatrix}"},
        {"向量", "\\vec{#0}"}, {"上划线", "\\overline{#0}"},
        {"括号", "\\left( #0 \\right)"},
        {"分段", "\\begin{cases} #0 & #0 \\\\ #0 & #0 \\end{cases}"}
    };
    auto* tplGrid = new QGridLayout();
    for (int i = 0; i < 12; ++i) {
        auto* btn = new QPushButton(QString::fromUtf8(templates[i].label), pane);
        btn->setObjectName(QStringLiteral("wizardMathButton"));
        const QString latex = QString::fromUtf8(templates[i].latex);
        connect(btn, &QPushButton::clicked, this, [this, latex]() { insertStructure(latex); });
        tplGrid->addWidget(btn, i / 6, i % 6);
    }
    root->addLayout(tplGrid);

    m_formulaInput = new QPlainTextEdit(pane);
    m_formulaInput->setObjectName(QStringLiteral("wizardFormulaInput"));
    m_formulaInput->setPlainText(QStringLiteral("E=\\frac{m}{c^2}"));
    m_formulaInput->setMinimumHeight(80);
    root->addWidget(m_formulaInput);

    auto* symStrip = new QGridLayout();
    symStrip->setObjectName(QStringLiteral("wizardSymbolStrip"));
    struct Sym { const char* glyph; const char* latex; };
    const Sym symbols[] = {
        {"α", "\\alpha"}, {"β", "\\beta"}, {"γ", "\\gamma"}, {"θ", "\\theta"},
        {"λ", "\\lambda"}, {"μ", "\\mu"}, {"π", "\\pi"}, {"σ", "\\sigma"},
        {"≤", "\\leq"}, {"≥", "\\geq"}, {"≠", "\\neq"}, {"∞", "\\infty"},
        {"∑", "\\sum"}, {"∫", "\\int"}, {"→", "\\rightarrow"}, {"∈", "\\in"}
    };
    for (int i = 0; i < 16; ++i) {
        auto* btn = new QPushButton(QString::fromUtf8(symbols[i].glyph), pane);
        btn->setObjectName(QStringLiteral("wizardSymbolButton"));
        btn->setToolTip(QString::fromUtf8(symbols[i].latex));
        const QString latex = QString::fromUtf8(symbols[i].latex);
        connect(btn, &QPushButton::clicked, this, [this, latex]() { insertStructure(latex); });
        symStrip->addWidget(btn, i / 8, i % 8);
    }
    root->addLayout(symStrip);

    auto* row = new QHBoxLayout();
    auto* convert = new QPushButton(QStringLiteral("转换为 LaTeX"), pane);
    convert->setObjectName(QStringLiteral("wizardFormulaConvert"));
    auto* clear = new QPushButton(QStringLiteral("清空"), pane);
    row->addWidget(convert);
    row->addWidget(clear);
    row->addStretch(1);
    root->addLayout(row);

    auto* cols = new QHBoxLayout();
    auto* left = new QVBoxLayout();
    left->addWidget(new QLabel(QStringLiteral("LaTeX 代码"), pane));
    m_formulaCode = new QPlainTextEdit(pane);
    m_formulaCode->setObjectName(QStringLiteral("wizardFormulaCode"));
    m_formulaCode->setReadOnly(true);
    left->addWidget(m_formulaCode, 1);
    auto* right = new QVBoxLayout();
    auto* envForm = new QFormLayout();
    m_formulaEnv = new QComboBox(pane);
    m_formulaEnv->addItems({QStringLiteral("行内 $...$"), QStringLiteral("独立 equation"),
                            QStringLiteral("编号 align")});
    m_formulaEnv->setCurrentIndex(1);
    envForm->addRow(QStringLiteral("公式环境"), m_formulaEnv);
    right->addLayout(envForm);
    right->addWidget(new QLabel(QStringLiteral("结构树（由 MathAst 解析）"), pane));
    m_formulaTree = new QTreeWidget(pane);
    m_formulaTree->setObjectName(QStringLiteral("wizardFormulaTree"));
    m_formulaTree->setHeaderLabels({QStringLiteral("节点"), QStringLiteral("内容")});
    right->addWidget(m_formulaTree, 1);
    cols->addLayout(left, 1);
    cols->addLayout(right, 1);
    root->addLayout(cols, 1);
    m_tabs->addTab(pane, QStringLiteral("公式"));

    connect(m_formulaInput, &QPlainTextEdit::textChanged, this, &CommandWizardDialog::onFormulaTextChanged);
    connect(convert, &QPushButton::clicked, this, &CommandWizardDialog::applyFormula);
    connect(clear, &QPushButton::clicked, this, [this]() {
        m_formulaInput->clear();
        setStatus(QStringLiteral("已清空公式输入"));
    });
}

void CommandWizardDialog::buildCiteTab() {
    auto* pane = new QWidget(m_tabs);
    pane->setObjectName(QStringLiteral("wizardPaneCite"));
    auto* grid = new QHBoxLayout(pane);
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setSpacing(16);

    auto* left = new QVBoxLayout();
    left->addWidget(new QLabel(QStringLiteral("从文献库选择"), pane));
    m_citeSearch = new QLineEdit(pane);
    m_citeSearch->setObjectName(QStringLiteral("wizardCiteSearch"));
    m_citeSearch->setPlaceholderText(QStringLiteral("输入作者、标题或年份筛选"));
    left->addWidget(m_citeSearch);
    m_citeList = new QListWidget(pane);
    m_citeList->setObjectName(QStringLiteral("wizardCiteList"));
    left->addWidget(m_citeList, 1);
    grid->addLayout(left, 3);

    auto* right = new QVBoxLayout();
    auto* codeHead = new QHBoxLayout();
    codeHead->addWidget(new QLabel(QStringLiteral("生成的 LaTeX"), pane));
    codeHead->addStretch(1);
    auto* convert = new QPushButton(QStringLiteral("转换为 LaTeX"), pane);
    convert->setObjectName(QStringLiteral("wizardCiteConvert"));
    auto* copy = new QPushButton(QStringLiteral("复制"), pane);
    codeHead->addWidget(convert);
    codeHead->addWidget(copy);
    right->addLayout(codeHead);
    m_citeChips = new QLabel(QStringLiteral("尚未选择文献"), pane);
    m_citeChips->setObjectName(QStringLiteral("wizardCiteChips"));
    m_citeChips->setWordWrap(true);
    right->addWidget(m_citeChips);
    m_citeCode = new QPlainTextEdit(pane);
    m_citeCode->setObjectName(QStringLiteral("wizardCiteCode"));
    m_citeCode->setReadOnly(true);
    right->addWidget(m_citeCode, 1);
    auto* note = new QLabel(QStringLiteral("勾选多篇合并为一条引用；键来自文献库。"), pane);
    note->setObjectName(QStringLiteral("wizardNote"));
    note->setWordWrap(true);
    right->addWidget(note);
    grid->addLayout(right, 2);
    m_tabs->addTab(pane, QStringLiteral("引用"));

    refreshCiteList();
    connect(m_citeSearch, &QLineEdit::textChanged, this, &CommandWizardDialog::filterCitations);
    connect(m_citeList, &QListWidget::itemChanged, this, &CommandWizardDialog::onCiteSelectionChanged);
    connect(convert, &QPushButton::clicked, this, &CommandWizardDialog::applyCitation);
    connect(copy, &QPushButton::clicked, this, &CommandWizardDialog::copyLatex);
}

QString CommandWizardDialog::generatedLatex() const {
    return m_generated;
}

QString CommandWizardDialog::currentLatex() const {
    switch (m_tabs->currentIndex()) {
        case kTabTable:   return m_tableCode->toPlainText();
        case kTabImage:   return m_imageCode->toPlainText();
        case kTabFormula: return m_formulaCode->toPlainText();
        case kTabCite:    return m_citeCode->toPlainText();
        default:          return QString();
    }
}

void CommandWizardDialog::setCurrentLatex(const QString& latex) {
    switch (m_tabs->currentIndex()) {
        case kTabTable:   m_tableCode->setPlainText(latex); break;
        case kTabImage:   m_imageCode->setPlainText(latex); break;
        case kTabFormula: m_formulaCode->setPlainText(latex); break;
        case kTabCite:    m_citeCode->setPlainText(latex); break;
        default: break;
    }
}

void CommandWizardDialog::regenerate() {
    if (m_updating) return;
    m_updating = true;

    // 旧接口兼容：wizardArgument 在表格页作为标题、在引用页作为引用键。
    // 正常 UI 不修改它；测试或外部代码注入时按页签语义使用。
    if (!m_argument->text().trimmed().isEmpty()) {
        const int idx = m_tabs->currentIndex();
        bool consumed = false;
        if (idx == kTabTable) {
            m_tableCaption->setText(m_argument->text());
            // 旧接口在无导入数据时以行数/列数生成空表骨架
            if (m_tablePreview->rowCount() == 0 && m_paste->toPlainText().trimmed().isEmpty()
                && m_loadedTablePath.isEmpty()) {
                m_tablePreview->setRowCount(m_rows->value());
                m_tablePreview->setColumnCount(m_cols->value());
            }
            consumed = true;
        } else if (idx == kTabCite && looksLikeCiteKeys(m_argument->text())) {
            m_selectedKeys = m_argument->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
            consumed = true;
        }
        if (consumed) {
            // 消费后清空，避免旧接口值持续覆盖新界面的正常输入
            const QSignalBlocker blocker(m_argument);
            m_argument->clear();
        }
    }

    switch (m_tabs->currentIndex()) {
        case kTabTable:   applyTable(); break;
        case kTabImage:   applyImage(); break;
        case kTabFormula: applyFormula(); break;
        case kTabCite:    applyCitation(); break;
        default: break;
    }
    m_generated = currentLatex();
    m_updating = false;
}

void CommandWizardDialog::onTypeChanged(int index) {
    if (index >= 0 && index < m_tabs->count() && m_tabs->currentIndex() != index)
        m_tabs->setCurrentIndex(index);
    regenerate();
}

void CommandWizardDialog::applyTable() {
    WizardTable data;
    if (!m_loadedTablePath.isEmpty() || m_tablePreview->rowCount() > 0) {
        // 文件 / 粘贴 / 兼容骨架的数据已载入预览；从预览回读
        QVector<QStringList> rows;
        for (int r = 0; r < m_tablePreview->rowCount(); ++r) {
            QStringList row;
            for (int c = 0; c < m_tablePreview->columnCount(); ++c) {
                QTableWidgetItem* it = m_tablePreview->item(r, c);
                row.append(it ? it->text() : QString());
            }
            rows.append(row);
        }
        data = WizardData::makeTable(rows, m_tableHeader->isChecked());
    } else {
        const QString text = m_paste->toPlainText().trimmed();
        if (!text.isEmpty()) {
            data = WizardData::parseDelimited(text, QLatin1Char('\t'));
            data.firstRowIsHeader = m_tableHeader->isChecked();
        }
    }
    if (data.isEmpty()) {
        m_tableCode->setPlainText(QStringLiteral("% 尚未导入表格数据\n% 请点击“从电脑选择表格文件”或在下方粘贴文本"));
        m_generated = m_tableCode->toPlainText();
        if (!m_updating) setStatus(QStringLiteral("请先导入表格数据"), true);
        return;
    }
    const WizardAlign align = m_tableAlign->currentIndex() == 0 ? WizardAlign::Left
        : m_tableAlign->currentIndex() == 2 ? WizardAlign::Right : WizardAlign::Center;
    const QString latex = WizardData::table(data, m_tableCaption->text(), m_tableLabel->text(),
                                             align, m_booktabs->isChecked(), m_tableScale->isChecked());
    m_tableCode->setPlainText(latex);
    m_generated = latex;
    if (!m_updating) setStatus(QStringLiteral("表格已转换为 LaTeX"));
}

void CommandWizardDialog::applyImage() {
    const QString path = m_loadedImagePath.isEmpty()
        ? QStringLiteral("figure.png") : relativeImagePath(m_loadedImagePath);
    const bool scale = m_imageWidth->text().trimmed().isEmpty();
    const QString latex = WizardData::image(path, m_imageWidth->text(), m_imageCaption->text(),
                                            m_imageLabel->text(), m_imageCentered->isChecked(),
                                            m_imageFloat->isChecked(), scale);
    m_imageCode->setPlainText(latex);
    m_generated = latex;
    if (!m_updating) setStatus(QStringLiteral("图片已转换为 LaTeX"));
}

void CommandWizardDialog::applyFormula() {
    const QString body = m_formulaInput->toPlainText().trimmed();
    const int envIndex = m_formulaEnv->currentIndex();
    const WizardFormulaEnv env = envIndex == 0 ? WizardFormulaEnv::Inline
        : envIndex == 2 ? WizardFormulaEnv::Align : WizardFormulaEnv::Equation;
    const QString latex = WizardData::formula(body, env);
    m_formulaCode->setPlainText(latex);
    m_generated = latex;

    m_formulaTree->clear();
    const MathNode root = MathAst::parse(body);
    for (const MathNode& child : root.children) {
        auto* item = new QTreeWidgetItem(m_formulaTree);
        item->setText(0, mathNodeTypeName(child.type));
        const QString brief = child.value.size() > 20
            ? child.value.left(20) + QStringLiteral("…") : child.value;
        item->setText(1, brief);
    }
    if (!m_updating) setStatus(QStringLiteral("公式已转换为 LaTeX"));
}

void CommandWizardDialog::applyCitation() {
    const QString latex = WizardData::citation(m_selectedKeys);
    m_citeCode->setPlainText(latex);
    m_generated = latex;
    m_citeChips->setText(m_selectedKeys.isEmpty() ? QStringLiteral("尚未选择文献")
                                                  : m_selectedKeys.join(QStringLiteral(" · ")));
    if (!m_updating) setStatus(QStringLiteral("引用已转换为 LaTeX"));
}

void CommandWizardDialog::insertStructure(const QString& latex) {
    QTextCursor cursor = m_formulaInput->textCursor();
    QString snippet = latex;
    const int pos = snippet.indexOf(QStringLiteral("#0"));
    if (pos >= 0) {
        snippet.remove(pos, 2);
        cursor.insertText(snippet);
        cursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, snippet.size() - pos);
    } else {
        cursor.insertText(snippet);
    }
    m_formulaInput->setFocus();
    setStatus(QStringLiteral("已插入公式结构，可继续键入"));
}

void CommandWizardDialog::chooseTableFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择表格文件"), QString(),
        QStringLiteral("表格文件 (*.xlsx *.csv *.tsv *.txt);;所有文件 (*)"));
    if (!path.isEmpty()) loadTableFile(path);
}

void CommandWizardDialog::loadTableFile(const QString& path) {
    QString error;
    QVector<QStringList> rows;
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("xlsx")) {
        if (!XlsxReader::read(path, rows, error)) {
            setStatus(error, true);
            QMessageBox::warning(this, QStringLiteral("表格导入失败"), error);
            return;
        }
    } else {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            setStatus(QStringLiteral("无法读取文件：%1").arg(path), true);
            return;
        }
        const QByteArray bytes = file.readAll();
        QString text = QString::fromUtf8(bytes);
        if (text.contains(QChar::ReplacementCharacter))
            text = QString::fromLocal8Bit(bytes);
        const WizardTable parsed = WizardData::parseDelimited(text,
            suffix == QLatin1String("tsv") ? QLatin1Char('\t') : QLatin1Char(','));
        rows = parsed.rows;
    }
    if (rows.isEmpty()) {
        setStatus(QStringLiteral("未识别到表格数据"), true);
        return;
    }

    m_loadedTablePath = path;
    WizardTable data = WizardData::makeTable(rows, true);
    const int cols = data.columnCount();
    m_tablePreview->clear();
    m_tablePreview->setColumnCount(cols);
    m_tablePreview->setRowCount(data.rows.size());
    QStringList headers;
    for (int c = 0; c < cols; ++c) headers.append(QStringLiteral("列 %1").arg(c + 1));
    m_tablePreview->setHorizontalHeaderLabels(headers);
    for (int r = 0; r < data.rows.size(); ++r) {
        for (int c = 0; c < cols; ++c) {
            m_tablePreview->setItem(r, c, new QTableWidgetItem(data.rows.at(r).value(c)));
        }
    }
    m_tableInfo->setText(QStringLiteral("已识别：%1 列 × %2 行 · %3")
                             .arg(cols).arg(data.rows.size()).arg(QFileInfo(path).fileName()));
    if (m_tableCaption->text().trimmed().isEmpty())
        m_tableCaption->setText(QFileInfo(path).completeBaseName());
    regenerate();
    setStatus(QStringLiteral("表格识别完成：%1 列 × %2 行").arg(cols).arg(data.rows.size()));
}

void CommandWizardDialog::chooseImageFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图片文件"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.pdf);;所有文件 (*)"));
    if (!path.isEmpty()) loadImageFile(path);
}

void CommandWizardDialog::loadImageFile(const QString& path) {
    const QFileInfo fi(path);
    m_loadedImagePath = path;
    const QString rel = relativeImagePath(path);
    QImageReader reader(path);
    const QSize size = reader.size();
    if (size.isValid() && !size.isEmpty()) {
        m_imageInfo->setText(QStringLiteral("已识别：%1 · %2 × %3 px · %4")
                                 .arg(rel).arg(size.width()).arg(size.height()).arg(fi.fileName()));
        QPixmap pix = QPixmap(path);
        if (!pix.isNull()) {
            const QPixmap scaled = pix.scaled(QSize(360, 220), Qt::KeepAspectRatio,
                                              Qt::SmoothTransformation);
            m_imagePreview->setPixmap(scaled);
        }
    } else {
        m_imageInfo->setText(QStringLiteral("已识别：%1 · PDF 不显示预览 · %2")
                                 .arg(rel, fi.fileName()));
        m_imagePreview->setText(QStringLiteral("PDF 文件不显示预览"));
    }
    if (m_imageCaption->text().trimmed() == QStringLiteral("图片标题"))
        m_imageCaption->setText(fi.completeBaseName());
    regenerate();
    setStatus(QStringLiteral("图片识别完成：%1").arg(fi.fileName()));
}

QString CommandWizardDialog::relativeImagePath(const QString& absolutePath) const {
    if (m_baseDir.isEmpty()) return QFileInfo(absolutePath).fileName();
    const QString rel = QDir(m_baseDir).relativeFilePath(absolutePath);
    return rel.isEmpty() ? QFileInfo(absolutePath).fileName() : rel;
}

void CommandWizardDialog::setBaseDirectory(const QString& dir) {
    m_baseDir = dir;
    if (!m_loadedImagePath.isEmpty()) regenerate();
}

void CommandWizardDialog::setCiteEntries(const QVector<WizardCiteItem>& entries) {
    m_citeEntries = entries;
    refreshCiteList();
}

void CommandWizardDialog::refreshCiteList() {
    if (!m_citeList) return;
    m_citeList->clear();
    for (const WizardCiteItem& item : m_citeEntries) {
        auto* listItem = new QListWidgetItem(m_citeList);
        listItem->setFlags(listItem->flags() | Qt::ItemIsUserCheckable);
        listItem->setCheckState(m_selectedKeys.contains(item.key) ? Qt::Checked : Qt::Unchecked);
        const QString label = QStringLiteral("%1  ·  %2  ·  %3")
            .arg(item.key, item.title, item.year);
        listItem->setText(label);
        listItem->setData(Qt::UserRole, item.key);
    }
    if (m_citeEntries.isEmpty())
        m_citeList->addItem(QStringLiteral("文献库为空；可在文献面板添加条目后重开向导"));
}

void CommandWizardDialog::filterCitations(const QString& text) {
    const QString q = text.trimmed().toLower();
    for (int i = 0; i < m_citeList->count(); ++i) {
        QListWidgetItem* item = m_citeList->item(i);
        item->setHidden(!q.isEmpty() && !item->text().toLower().contains(q));
    }
}

void CommandWizardDialog::onCiteSelectionChanged() {
    QStringList keys;
    for (int i = 0; i < m_citeList->count(); ++i) {
        QListWidgetItem* item = m_citeList->item(i);
        if (item->checkState() == Qt::Checked && !item->text().startsWith(QStringLiteral("文献库为空")))
            keys.append(item->data(Qt::UserRole).toString());
    }
    m_selectedKeys = keys;
    regenerate();
}

void CommandWizardDialog::onTablePasteChanged() {
    m_loadedTablePath.clear();
    const QString text = m_paste->toPlainText().trimmed();
    if (text.isEmpty()) return;
    WizardTable data = WizardData::parseDelimited(text, QLatin1Char('\t'));
    if (data.rows.isEmpty())
        data = WizardData::parseDelimited(text, QLatin1Char(','));
    data.firstRowIsHeader = m_tableHeader->isChecked();
    const int cols = data.columnCount();
    m_tablePreview->clear();
    m_tablePreview->setColumnCount(cols);
    m_tablePreview->setRowCount(data.rows.size());
    QStringList headers;
    for (int c = 0; c < cols; ++c) headers.append(QStringLiteral("列 %1").arg(c + 1));
    m_tablePreview->setHorizontalHeaderLabels(headers);
    for (int r = 0; r < data.rows.size(); ++r)
        for (int c = 0; c < cols; ++c)
            m_tablePreview->setItem(r, c, new QTableWidgetItem(data.rows.at(r).value(c)));
    m_tableInfo->setText(QStringLiteral("已识别：%1 列 × %2 行 · 粘贴文本")
                             .arg(cols).arg(data.rows.size()));
    regenerate();
}

void CommandWizardDialog::onTableOptionChanged() { regenerate(); }
void CommandWizardDialog::onImageOptionChanged() { regenerate(); }

void CommandWizardDialog::onFormulaTextChanged() {
    regenerate();
}

void CommandWizardDialog::copyLatex() {
    const QString latex = currentLatex();
    if (latex.isEmpty()) {
        setStatus(QStringLiteral("没有可复制的内容"), true);
        return;
    }
    if (QClipboard* clip = QGuiApplication::clipboard()) clip->setText(latex);
    setStatus(QStringLiteral("已复制 LaTeX 到剪贴板"));
}

void CommandWizardDialog::setStatus(const QString& message, bool error) {
    if (!m_status) return;
    m_status->setText(message);
    m_status->setStyleSheet(error
        ? QStringLiteral("color:%1;").arg(theme::tokenColor("dangerText"))
        : QStringLiteral("color:%1;").arg(theme::tokenColor("textMuted")));
}

} // namespace paper
