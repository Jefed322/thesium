#include "FormulaEditorDialog.h"

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStringList>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

namespace paper {
namespace {

QString pathToString(const QVector<int>& path) {
    QStringList parts;
    for (int i : path) parts.append(QString::number(i));
    return parts.join(QLatin1Char(','));
}

QVector<int> pathFromString(const QString& s) {
    QVector<int> out;
    if (s.isEmpty()) return out;
    const QStringList parts = s.split(QLatin1Char(','));
    bool ok = false;
    for (const QString& p : parts) {
        const int v = p.toInt(&ok);
        if (!ok) return QVector<int>();
        out.append(v);
    }
    return out;
}

MathNode* nodeAtPath(MathNode& root, const QVector<int>& path) {
    MathNode* cur = &root;
    for (int idx : path) {
        if (idx < 0 || idx >= cur->children.size()) return nullptr;
        cur = &cur->children[idx];
    }
    return cur;
}

MathNode groupNode(const QString& inner) {
    MathNode n;
    n.type = MathNodeType::Text;
    n.value = QLatin1Char('{') + inner + QLatin1Char('}');
    return n;
}

MathNode groupOf(const MathNode& n) {
    return groupNode(MathAst::toLatex(n));
}

MathNode tokenNode(const QString& v) {
    MathNode n;
    n.type = MathNodeType::Token;
    n.value = v;
    return n;
}

MathNode baseOf(const MathNode& n) {
    if (n.type == MathNodeType::Token) return n;
    return groupOf(n);
}

void fillTree(QTreeWidgetItem* parent, const MathNode& node, const QVector<int>& path) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, mathNodeTypeName(node.type));
    const QString brief = node.value.size() > 24
        ? node.value.left(24) + QStringLiteral("...")
        : node.value;
    item->setText(1, brief);
    item->setData(0, Qt::UserRole, QVariant::fromValue(pathToString(path)));
    QVector<int> childPath = path;
    for (int i = 0; i < node.children.size(); ++i) {
        childPath.append(i);
        fillTree(item, node.children.at(i), childPath);
        childPath.removeLast();
    }
}

} // namespace

FormulaEditorDialog::FormulaEditorDialog(const QString& latex, QWidget* parent)
    : QDialog(parent), m_latex(latex) {
    setWindowTitle(QStringLiteral("公式编辑器"));
    resize(760, 480);

    auto* rootLayout = new QVBoxLayout(this);
    auto* columns = new QHBoxLayout;

    auto* left = new QVBoxLayout;
    left->addWidget(new QLabel(QStringLiteral("结构化编辑"), this));
    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels(QStringList() << QStringLiteral("节点")
                                          << QStringLiteral("内容"));
    left->addWidget(m_tree, 1);

    auto* buttonsGrid = new QGridLayout;
    auto* fracBtn = new QPushButton(QStringLiteral("插入分数"), this);
    auto* sqrtBtn = new QPushButton(QStringLiteral("插入根式"), this);
    auto* subBtn = new QPushButton(QStringLiteral("插入下标"), this);
    auto* supBtn = new QPushButton(QStringLiteral("插入上标"), this);
    auto* matrixBtn = new QPushButton(QStringLiteral("插入矩阵"), this);
    auto* fenceBtn = new QPushButton(QStringLiteral("插入围栏"), this);
    buttonsGrid->addWidget(fracBtn, 0, 0);
    buttonsGrid->addWidget(sqrtBtn, 0, 1);
    buttonsGrid->addWidget(subBtn, 1, 0);
    buttonsGrid->addWidget(supBtn, 1, 1);
    buttonsGrid->addWidget(matrixBtn, 2, 0);
    buttonsGrid->addWidget(fenceBtn, 2, 1);
    left->addLayout(buttonsGrid);

    auto* right = new QVBoxLayout;
    right->addWidget(new QLabel(QStringLiteral("LaTeX 源码"), this));
    m_raw = new QPlainTextEdit(this);
    m_raw->setPlainText(latex);
    right->addWidget(m_raw, 1);

    columns->addLayout(left, 1);
    columns->addLayout(right, 1);
    rootLayout->addLayout(columns, 1);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                     Qt::Horizontal, this);
    rootLayout->addWidget(m_buttons);

    connect(m_raw, &QPlainTextEdit::textChanged, this, &FormulaEditorDialog::onRawTextChanged);
    connect(fracBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertFraction);
    connect(sqrtBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertSqrt);
    connect(subBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertSubscript);
    connect(supBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertSuperscript);
    connect(matrixBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertMatrix);
    connect(fenceBtn, &QPushButton::clicked, this, &FormulaEditorDialog::insertFence);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &FormulaEditorDialog::accept);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    rebuildTree();
}

QString FormulaEditorDialog::edit(const QString& latex, QWidget* parent) {
    FormulaEditorDialog dialog(latex, parent);
    if (dialog.exec() == QDialog::Accepted) return dialog.latex();
    return latex;
}

void FormulaEditorDialog::accept() {
    m_latex = MathAst::toLatex(MathAst::parse(m_raw->toPlainText()));
    QDialog::accept();
}

void FormulaEditorDialog::onRawTextChanged() {
    if (m_syncing) return;
    m_latex = MathAst::toLatex(MathAst::parse(m_raw->toPlainText()));
    rebuildTree();
}

void FormulaEditorDialog::rebuildTree() {
    m_tree->clear();
    const MathNode root = MathAst::parse(m_raw->toPlainText());
    for (int i = 0; i < root.children.size(); ++i) {
        QVector<int> path;
        path.append(i);
        fillTree(m_tree->invisibleRootItem(), root.children.at(i), path);
    }
    m_tree->expandAll();
}

QVector<int> FormulaEditorDialog::selectedPath() const {
    QTreeWidgetItem* item = m_tree->currentItem();
    if (!item) return QVector<int>();
    return pathFromString(item->data(0, Qt::UserRole).toString());
}

void FormulaEditorDialog::insertStructure(MathNodeType type) {
    if (m_syncing) return;
    MathNode root = MathAst::parse(m_raw->toPlainText());
    const QVector<int> path = selectedPath();
    MathNode* target = path.isEmpty() ? nullptr : nodeAtPath(root, path);
    const MathNode base = target ? *target : tokenNode(QStringLiteral("x"));

    MathNode node;
    switch (type) {
        case MathNodeType::Fraction:
            node.type = MathNodeType::Fraction;
            node.value = QStringLiteral("\\frac");
            node.children.append(groupOf(base));
            node.children.append(groupNode(QStringLiteral("y")));
            break;
        case MathNodeType::Sqrt:
            node.type = MathNodeType::Sqrt;
            node.value = QStringLiteral("\\sqrt");
            node.children.append(groupOf(base));
            break;
        case MathNodeType::Subscript:
            node.type = MathNodeType::Subscript;
            node.children.append(baseOf(base));
            node.children.append(tokenNode(QStringLiteral("i")));
            break;
        case MathNodeType::Superscript:
            node.type = MathNodeType::Superscript;
            node.children.append(baseOf(base));
            node.children.append(tokenNode(QStringLiteral("2")));
            break;
        case MathNodeType::Matrix:
            node.type = MathNodeType::Matrix;
            node.value = QStringLiteral("matrix");
            node.children.append(tokenNode(QStringLiteral("a ")));
            node.children.append(tokenNode(QStringLiteral("&")));
            node.children.append(tokenNode(QStringLiteral(" b ")));
            node.children.append(tokenNode(QStringLiteral("\\\\")));
            node.children.append(tokenNode(QStringLiteral(" c ")));
            node.children.append(tokenNode(QStringLiteral("&")));
            node.children.append(tokenNode(QStringLiteral(" d ")));
            break;
        case MathNodeType::Fence:
            node.type = MathNodeType::Fence;
            node.value = QStringLiteral("\\left");
            node.leftDelim = QStringLiteral("(");
            node.rightDelim = QStringLiteral(")");
            node.children.append(baseOf(base));
            break;
        default:
            return;
    }

    if (target) *target = node;
    else root.children.append(node);

    m_syncing = true;
    m_raw->setPlainText(MathAst::toLatex(root));
    m_syncing = false;
    m_latex = m_raw->toPlainText();
    rebuildTree();
}

void FormulaEditorDialog::insertFraction() { insertStructure(MathNodeType::Fraction); }
void FormulaEditorDialog::insertSqrt() { insertStructure(MathNodeType::Sqrt); }
void FormulaEditorDialog::insertSubscript() { insertStructure(MathNodeType::Subscript); }
void FormulaEditorDialog::insertSuperscript() { insertStructure(MathNodeType::Superscript); }
void FormulaEditorDialog::insertMatrix() { insertStructure(MathNodeType::Matrix); }
void FormulaEditorDialog::insertFence() { insertStructure(MathNodeType::Fence); }

} // namespace paper
