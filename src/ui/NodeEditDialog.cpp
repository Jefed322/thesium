#include "NodeEditDialog.h"

#include "AstNode.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

NodeEditDialog::NodeEditDialog(const paper::AstNode* node,
                               const paper::NodeCapability& cap,
                               const QString& source, QWidget* parent)
    : QDialog(parent), m_node(node), m_cap(cap), m_source(source) {
    setWindowTitle(QStringLiteral("编辑节点 · ") + cap.nodeType);
    resize(600, 480);

    auto* root = new QVBoxLayout(this);
    auto* head = new QLabel(paper::NodeEditor::describeNode(node));
    head->setWordWrap(true);
    root->addWidget(head);

    if (node && node->type == paper::NodeType::Cite) {
        m_deleteCiteButton = new QPushButton(QStringLiteral("删除引用"), this);
        m_deleteCiteButton->setObjectName(QStringLiteral("deleteCitationButton"));
        m_deleteCiteButton->setToolTip(
            QStringLiteral("整条移除 \\cite 命令；不会留下 \\cite{} 空命令。"));
        root->addWidget(m_deleteCiteButton);
        connect(m_deleteCiteButton, &QPushButton::clicked, this, [this]() {
            const paper::NodeEdit e = paper::NodeEditor::removeNode(m_source, m_node);
            if (!e.ok) {
                if (m_preview) m_preview->setText(e.error);
                return;
            }
            m_edits.clear();
            m_edits.append(e);
            accept();
        });
    }

    if (cap.textEditable) {
        auto* group = new QGroupBox(QStringLiteral("节点文本"), this);
        auto* layout = new QVBoxLayout(group);
        m_textEdit = new QPlainTextEdit(group);
        m_textEdit->setPlainText(cap.text);
        m_textEdit->setMinimumHeight(110);
        layout->addWidget(m_textEdit);
        root->addWidget(group);
    }

    if (cap.rawEditable) {
        auto* group = new QGroupBox(QStringLiteral("原始 LaTeX"), this);
        auto* layout = new QVBoxLayout(group);
        auto* hint = new QLabel(
            QStringLiteral("此处逐字节写回源码，不自动转义 LaTeX。大括号需成对；"
                           "verbatim / 注释内容按原文保存。提交后可在源码视图单步撤销。"),
            group);
        hint->setWordWrap(true);
        layout->addWidget(hint);
        m_rawEdit = new QPlainTextEdit(group);
        m_rawEdit->setObjectName(QStringLiteral("rawLatexEdit"));
        m_rawEdit->setPlainText(cap.rawText);
        m_rawEdit->setMinimumHeight(160);
        QFont mono(QStringLiteral("Consolas"));
        mono.setStyleHint(QFont::Monospace);
        m_rawEdit->setFont(mono);
        layout->addWidget(m_rawEdit);
        root->addWidget(group);
    }

    auto* form = new QFormLayout;
    if (cap.properties.contains(QStringLiteral("level"))) {
        m_levelCombo = new QComboBox(this);
        const QStringList levels = {QStringLiteral("1 · 章 chapter"),
                                    QStringLiteral("2 · 节 section"),
                                    QStringLiteral("3 · 小节 subsection"),
                                    QStringLiteral("4 · 小小节 subsubsection"),
                                    QStringLiteral("5 · 段 paragraph"),
                                    QStringLiteral("6 · 小段 subparagraph")};
        m_levelCombo->addItems(levels);
        m_levelCombo->setCurrentIndex(qBound(1, cap.level, levels.size()) - 1);
        form->addRow(QStringLiteral("标题级别"), m_levelCombo);
    }
    if (cap.properties.contains(QStringLiteral("cmd"))) {
        m_styleCombo = new QComboBox(this);
        m_styleCombo->addItems(paper::NodeEditor::emphasisCommands());
        m_styleCombo->setCurrentText(cap.cmd);
        form->addRow(QStringLiteral("强调样式"), m_styleCombo);
    }
    if (cap.properties.contains(QStringLiteral("env"))) {
        m_envCombo = new QComboBox(this);
        m_envCombo->addItems(paper::NodeEditor::environmentNames());
        m_envCombo->setCurrentText(cap.env);
        form->addRow(QStringLiteral("环境名"), m_envCombo);
    }
    if (cap.properties.contains(QStringLiteral("keys"))) {
        m_keysEdit = new QLineEdit(cap.keys.join(QStringLiteral(",")), this);
        m_keysEdit->setPlaceholderText(QStringLiteral("多个 key 用逗号分隔"));
        form->addRow(QStringLiteral("Citation keys"), m_keysEdit);
    }
    if (cap.properties.contains(QStringLiteral("key"))) {
        m_keyEdit = new QLineEdit(cap.key, this);
        form->addRow(QStringLiteral("标签 key"), m_keyEdit);
    }
    if (cap.properties.contains(QStringLiteral("label"))) {
        m_labelEdit = new QLineEdit(cap.label, this);
        m_labelEdit->setPlaceholderText(QStringLiteral("留空则移除可选标签"));
        form->addRow(QStringLiteral("列表项标签"), m_labelEdit);
    }
    if (cap.properties.contains(QStringLiteral("envSpec"))) {
        m_envSpecEdit = new QLineEdit(cap.env == QStringLiteral("tabular")
                                          ? node->meta.value(QStringLiteral("colspec")).toString()
                                          : QStringLiteral("lcc"), this);
        m_envSpecEdit->setPlaceholderText(QStringLiteral("列格式，如 lcc 或 |l|c|r|"));
        form->addRow(QStringLiteral("表格列格式"), m_envSpecEdit);
    }
    if (cap.properties.contains(QStringLiteral("path"))) {
        m_pathEdit = new QLineEdit(cap.path, this);
        m_pathEdit->setPlaceholderText(QStringLiteral("图片文件路径"));
        form->addRow(QStringLiteral("图片路径"), m_pathEdit);
    }
    if (cap.properties.contains(QStringLiteral("width"))) {
        m_widthEdit = new QLineEdit(cap.width.isEmpty() ? QStringLiteral("0.8\\textwidth")
                                                       : cap.width, this);
        form->addRow(QStringLiteral("显示宽度"), m_widthEdit);
    }
    if (form->rowCount() > 0) {
        auto* group = new QGroupBox(QStringLiteral("节点属性"), this);
        group->setLayout(form);
        root->addWidget(group);
    }

    m_preview = new QLabel(this);
    m_preview->setTextFormat(Qt::PlainText);
    m_preview->setWordWrap(true);
    root->addWidget(m_preview);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     this);
    root->addWidget(m_buttons);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto changed = [this]() { rebuildEdits(); };
    if (m_textEdit) connect(m_textEdit, &QPlainTextEdit::textChanged, this, changed);
    if (m_rawEdit) connect(m_rawEdit, &QPlainTextEdit::textChanged, this, changed);
    if (m_levelCombo) connect(m_levelCombo, &QComboBox::currentIndexChanged, this, changed);
    if (m_styleCombo) connect(m_styleCombo, &QComboBox::currentTextChanged, this, changed);
    if (m_envCombo) connect(m_envCombo, &QComboBox::currentTextChanged, this, changed);
    if (m_keysEdit) connect(m_keysEdit, &QLineEdit::textChanged, this, changed);
    if (m_keyEdit) connect(m_keyEdit, &QLineEdit::textChanged, this, changed);
    if (m_labelEdit) connect(m_labelEdit, &QLineEdit::textChanged, this, changed);
    if (m_envSpecEdit) connect(m_envSpecEdit, &QLineEdit::textChanged, this, changed);
    if (m_pathEdit) connect(m_pathEdit, &QLineEdit::textChanged, this, changed);
    if (m_widthEdit) connect(m_widthEdit, &QLineEdit::textChanged, this, changed);

    rebuildEdits();
}

void NodeEditDialog::rebuildEdits() {
    m_edits.clear();
    bool hasError = false;
    if (m_textEdit) {
        const paper::NodeEdit e = paper::NodeEditor::replaceText(
            m_source, m_node, m_textEdit->toPlainText());
        if (e.ok) m_edits.append(e);
    }
    if (m_rawEdit) {
        const paper::NodeEdit e = paper::NodeEditor::replaceRaw(
            m_source, m_node, m_rawEdit->toPlainText());
        if (!e.ok) {
            m_edits.clear();
            hasError = true;
            m_preview->setText(QStringLiteral("无法提交：%1").arg(e.error));
            m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }
        m_edits.append(e);
    }

    auto addProperty = [this, &hasError](const QString& name, const QVariant& value) {
        const QVector<paper::NodeEdit> edits =
            paper::NodeEditor::setProperty(m_source, m_node, name, value);
        for (const paper::NodeEdit& e : edits) {
            if (e.ok) {
                m_edits.append(e);
            } else {
                m_edits.clear();
                hasError = true;
                m_preview->setText(QStringLiteral("无法提交：%1").arg(e.error));
                m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
                return;
            }
        }
    };
    if (m_levelCombo) addProperty(QStringLiteral("level"), m_levelCombo->currentIndex() + 1);
    if (m_styleCombo) addProperty(QStringLiteral("cmd"), m_styleCombo->currentText());
    if (m_envCombo) addProperty(QStringLiteral("env"), m_envCombo->currentText());
    if (m_keysEdit) addProperty(QStringLiteral("keys"), m_keysEdit->text());
    if (m_keyEdit) addProperty(QStringLiteral("key"), m_keyEdit->text());
    if (m_labelEdit) addProperty(QStringLiteral("label"), m_labelEdit->text());
    if (m_envSpecEdit) addProperty(QStringLiteral("envSpec"), m_envSpecEdit->text());
    if (m_pathEdit) addProperty(QStringLiteral("path"), m_pathEdit->text());
    if (m_widthEdit) addProperty(QStringLiteral("width"), m_widthEdit->text());

    if (hasError) return;

    if (m_edits.isEmpty()) {
        m_preview->setText(QStringLiteral("没有变更。"));
        m_buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
        return;
    }

    int cursor = -1;
    const QString updated = paper::NodeEditor::applyEdits(m_source, m_edits, &cursor);
    int minPos = m_source.size();
    for (const paper::NodeEdit& e : m_edits) minPos = qMin(minPos, e.pos);
    const int from = qMax(0, minPos - 10);
    const int len = 90;
    if (m_rawEdit) {
        auto brief = [](const QString& s) {
            return s.size() <= 600 ? s : s.left(600) + QStringLiteral(" …（已省略）");
        };
        m_preview->setText(
            QStringLiteral("原始片段（旧）：\n%1\n\n原始片段（新）：\n%2\n\n源码预览（新）：\n%3")
                .arg(brief(m_cap.rawText), brief(m_rawEdit->toPlainText()),
                     brief(updated.mid(from, 240))));
    } else {
        m_preview->setText(QStringLiteral("源码预览（旧）：\n%1\n\n源码预览（新）：\n%2")
                               .arg(m_source.mid(from, len), updated.mid(from, len)));
    }
    m_buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
}
