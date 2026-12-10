#include "SymbolPanel.h"

#include "Theme.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolTip>
#include <QVBoxLayout>

namespace paper {
namespace {

QVector<SymbolEntry> greek() {
    return {
        {QStringLiteral("α"), QStringLiteral("\\alpha"), QStringLiteral("阿尔法，角度或显著性水平")},
        {QStringLiteral("β"), QStringLiteral("\\beta"), QStringLiteral("贝塔，回归系数")},
        {QStringLiteral("γ"), QStringLiteral("\\gamma"), QStringLiteral("伽马，伽马分布")},
        {QStringLiteral("δ"), QStringLiteral("\\delta"), QStringLiteral("德尔塔，微小量")},
        {QStringLiteral("θ"), QStringLiteral("\\theta"), QStringLiteral("西塔，未知参数")},
        {QStringLiteral("λ"), QStringLiteral("\\lambda"), QStringLiteral("兰姆达，特征值")},
        {QStringLiteral("μ"), QStringLiteral("\\mu"), QStringLiteral("缪，总体均值")},
        {QStringLiteral("π"), QStringLiteral("\\pi"), QStringLiteral("派，圆周率")},
        {QStringLiteral("ρ"), QStringLiteral("\\rho"), QStringLiteral("柔，相关系数")},
        {QStringLiteral("σ"), QStringLiteral("\\sigma"), QStringLiteral("西格玛，标准差")},
        {QStringLiteral("φ"), QStringLiteral("\\phi"), QStringLiteral("斐，欧拉函数")},
        {QStringLiteral("ω"), QStringLiteral("\\omega"), QStringLiteral("欧米伽，角频率")}
    };
}

QVector<SymbolEntry> ops() {
    return {
        {QStringLiteral("±"), QStringLiteral("\\pm"), QStringLiteral("正负号")},
        {QStringLiteral("×"), QStringLiteral("\\times"), QStringLiteral("乘号")},
        {QStringLiteral("÷"), QStringLiteral("\\div"), QStringLiteral("除号")},
        {QStringLiteral("·"), QStringLiteral("\\cdot"), QStringLiteral("点乘")},
        {QStringLiteral("∘"), QStringLiteral("\\circ"), QStringLiteral("复合运算")},
        {QStringLiteral("⊕"), QStringLiteral("\\oplus"), QStringLiteral("直和")},
        {QStringLiteral("⊗"), QStringLiteral("\\otimes"), QStringLiteral("张量积")},
        {QStringLiteral("∪"), QStringLiteral("\\cup"), QStringLiteral("并集")},
        {QStringLiteral("∩"), QStringLiteral("\\cap"), QStringLiteral("交集")},
        {QStringLiteral("∅"), QStringLiteral("\\emptyset"), QStringLiteral("空集")},
        {QStringLiteral("∇"), QStringLiteral("\\nabla"), QStringLiteral("梯度算子")},
        {QStringLiteral("∂"), QStringLiteral("\\partial"), QStringLiteral("偏导数")}
    };
}

QVector<SymbolEntry> relations() {
    return {
        {QStringLiteral("≤"), QStringLiteral("\\leq"), QStringLiteral("小于等于")},
        {QStringLiteral("≥"), QStringLiteral("\\geq"), QStringLiteral("大于等于")},
        {QStringLiteral("≠"), QStringLiteral("\\neq"), QStringLiteral("不等于")},
        {QStringLiteral("≈"), QStringLiteral("\\approx"), QStringLiteral("约等于")},
        {QStringLiteral("≡"), QStringLiteral("\\equiv"), QStringLiteral("恒等于")},
        {QStringLiteral("∝"), QStringLiteral("\\propto"), QStringLiteral("正比于")},
        {QStringLiteral("≪"), QStringLiteral("\\ll"), QStringLiteral("远小于")},
        {QStringLiteral("≫"), QStringLiteral("\\gg"), QStringLiteral("远大于")},
        {QStringLiteral("⊂"), QStringLiteral("\\subset"), QStringLiteral("真子集")},
        {QStringLiteral("⊆"), QStringLiteral("\\subseteq"), QStringLiteral("子集")},
        {QStringLiteral("∈"), QStringLiteral("\\in"), QStringLiteral("属于")},
        {QStringLiteral("∉"), QStringLiteral("\\notin"), QStringLiteral("不属于")}
    };
}

QVector<SymbolEntry> arrows() {
    return {
        {QStringLiteral("→"), QStringLiteral("\\rightarrow"), QStringLiteral("右箭头")},
        {QStringLiteral("←"), QStringLiteral("\\leftarrow"), QStringLiteral("左箭头")},
        {QStringLiteral("↔"), QStringLiteral("\\leftrightarrow"), QStringLiteral("双向箭头")},
        {QStringLiteral("⇒"), QStringLiteral("\\Rightarrow"), QStringLiteral("推出")},
        {QStringLiteral("⇐"), QStringLiteral("\\Leftarrow"), QStringLiteral("被推出")},
        {QStringLiteral("⇔"), QStringLiteral("\\Leftrightarrow"), QStringLiteral("当且仅当")},
        {QStringLiteral("↦"), QStringLiteral("\\mapsto"), QStringLiteral("映射到")},
        {QStringLiteral("↑"), QStringLiteral("\\uparrow"), QStringLiteral("向上箭头")},
        {QStringLiteral("↓"), QStringLiteral("\\downarrow"), QStringLiteral("向下箭头")},
        {QStringLiteral("↗"), QStringLiteral("\\nearrow"), QStringLiteral("右上箭头")},
        {QStringLiteral("⟶"), QStringLiteral("\\longrightarrow"), QStringLiteral("长右箭头")},
        {QStringLiteral("⇌"), QStringLiteral("\\rightleftharpoons"), QStringLiteral("可逆反应")}
    };
}

QVector<SymbolEntry> integrals() {
    return {
        {QStringLiteral("∑"), QStringLiteral("\\sum"), QStringLiteral("求和")},
        {QStringLiteral("∏"), QStringLiteral("\\prod"), QStringLiteral("连乘")},
        {QStringLiteral("∫"), QStringLiteral("\\int"), QStringLiteral("积分")},
        {QStringLiteral("∬"), QStringLiteral("\\iint"), QStringLiteral("二重积分")},
        {QStringLiteral("∭"), QStringLiteral("\\iiint"), QStringLiteral("三重积分")},
        {QStringLiteral("∮"), QStringLiteral("\\oint"), QStringLiteral("环路积分")},
        {QStringLiteral("lim"), QStringLiteral("\\lim"), QStringLiteral("极限")},
        {QStringLiteral("∞"), QStringLiteral("\\infty"), QStringLiteral("无穷大")},
        {QStringLiteral("∑ⁿ"), QStringLiteral("\\sum_{i=1}^{n}"), QStringLiteral("带上下限求和")},
        {QStringLiteral("∫ₐᵇ"), QStringLiteral("\\int_a^b"), QStringLiteral("定积分")}
    };
}

QVector<SymbolEntry> sets() {
    return {
        {QStringLiteral("∀"), QStringLiteral("\\forall"), QStringLiteral("任意")},
        {QStringLiteral("∃"), QStringLiteral("\\exists"), QStringLiteral("存在")},
        {QStringLiteral("∄"), QStringLiteral("\\nexists"), QStringLiteral("不存在")},
        {QStringLiteral("⊆"), QStringLiteral("\\subseteq"), QStringLiteral("包含于")},
        {QStringLiteral("⊇"), QStringLiteral("\\supseteq"), QStringLiteral("包含")},
        {QStringLiteral("∖"), QStringLiteral("\\setminus"), QStringLiteral("差集")},
        {QStringLiteral("⊥"), QStringLiteral("\\perp"), QStringLiteral("垂直")},
        {QStringLiteral("∥"), QStringLiteral("\\parallel"), QStringLiteral("平行")},
        {QStringLiteral("∠"), QStringLiteral("\\angle"), QStringLiteral("角")}
    };
}

QVector<SymbolEntry> functions() {
    return {
        {QStringLiteral("sin"), QStringLiteral("\\sin"), QStringLiteral("正弦")},
        {QStringLiteral("cos"), QStringLiteral("\\cos"), QStringLiteral("余弦")},
        {QStringLiteral("tan"), QStringLiteral("\\tan"), QStringLiteral("正切")},
        {QStringLiteral("log"), QStringLiteral("\\log"), QStringLiteral("对数")},
        {QStringLiteral("ln"), QStringLiteral("\\ln"), QStringLiteral("自然对数")},
        {QStringLiteral("exp"), QStringLiteral("\\exp"), QStringLiteral("指数函数")},
        {QStringLiteral("max"), QStringLiteral("\\max"), QStringLiteral("最大值")},
        {QStringLiteral("min"), QStringLiteral("\\min"), QStringLiteral("最小值")},
        {QStringLiteral("det"), QStringLiteral("\\det"), QStringLiteral("行列式")},
        {QStringLiteral("gcd"), QStringLiteral("\\gcd"), QStringLiteral("最大公约数")}
    };
}

QVector<SymbolEntry> misc() {
    return {
        {QStringLiteral("…"), QStringLiteral("\\ldots"), QStringLiteral("省略号")},
        {QStringLiteral("⋮"), QStringLiteral("\\vdots"), QStringLiteral("竖省略号")},
        {QStringLiteral("⋱"), QStringLiteral("\\ddots"), QStringLiteral("斜省略号")},
        {QStringLiteral("°"), QStringLiteral("^{\\circ}"), QStringLiteral("度数")},
        {QStringLiteral("′"), QStringLiteral("^{\\prime}"), QStringLiteral("一阶导")},
        {QStringLiteral("″"), QStringLiteral("^{\\prime\\prime}"), QStringLiteral("二阶导")},
        {QStringLiteral("¯"), QStringLiteral("\\bar{}"), QStringLiteral("上划线")},
        {QStringLiteral("^"), QStringLiteral("\\hat{}"), QStringLiteral("上三角帽")},
        {QStringLiteral("~"), QStringLiteral("\\tilde{}"), QStringLiteral("上波浪号")},
        {QStringLiteral("→"), QStringLiteral("\\vec{}"), QStringLiteral("向量记号")},
        {QStringLiteral("□"), QStringLiteral("\\square"), QStringLiteral("方框，证毕")},
        {QStringLiteral("∎"), QStringLiteral("\\blacksquare"), QStringLiteral("实心方框")}
    };
}

} // namespace

SymbolPanel::SymbolPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("symbolPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    m_category = new QComboBox(this);
    m_category->setObjectName(QStringLiteral("symbolCategory"));
    m_category->addItems(categories());
    root->addWidget(m_category);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("symbolSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索名称、命令或中文注释"));
    root->addWidget(m_search);

    m_grid = new QGridLayout();
    m_grid->setObjectName(QStringLiteral("symbolGrid"));
    root->addLayout(m_grid, 1);

    auto* hint = new QLabel(QStringLiteral("点击符号插入光标处；悬停查看中文说明"), this);
    hint->setObjectName(QStringLiteral("symbolHint"));
    root->addWidget(hint);

    connect(m_category, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SymbolPanel::rebuildGrid);
    connect(m_search, &QLineEdit::textChanged, this, &SymbolPanel::onSearchChanged);
    rebuildGrid();
}

QStringList SymbolPanel::categories() {
    return {QStringLiteral("希腊字母"), QStringLiteral("运算符"), QStringLiteral("关系符"),
            QStringLiteral("箭头"), QStringLiteral("积分与求和"), QStringLiteral("集合与逻辑"),
            QStringLiteral("常用函数"), QStringLiteral("排版符号")};
}

QVector<SymbolEntry> SymbolPanel::entries(const QString& category) {
    if (category == QStringLiteral("运算符")) return ops();
    if (category == QStringLiteral("关系符")) return relations();
    if (category == QStringLiteral("箭头")) return arrows();
    if (category == QStringLiteral("积分与求和")) return integrals();
    if (category == QStringLiteral("集合与逻辑")) return sets();
    if (category == QStringLiteral("常用函数")) return functions();
    if (category == QStringLiteral("排版符号")) return misc();
    return greek();
}

QStringList SymbolPanel::symbols(const QString& category) {
    QStringList out;
    for (const SymbolEntry& entry : entries(category)) out.append(entry.latex);
    return out;
}

void SymbolPanel::onSearchChanged(const QString& text) {
    m_filter = text.trimmed();
    rebuildGrid();
}

void SymbolPanel::rebuildGrid() {
    while (m_grid->count() > 0) {
        QLayoutItem* item = m_grid->takeAt(0);
        if (item->widget()) delete item->widget();
        delete item;
    }
    const QString category = m_category && m_category->currentIndex() >= 0
        ? m_category->currentText() : categories().first();
    const QVector<SymbolEntry> all = entries(category);
    const QString needle = m_filter.toLower();

    int row = 0;
    int col = 0;
    for (const SymbolEntry& entry : all) {
        const QString hay = (entry.glyph + QLatin1Char(' ') + entry.latex + QLatin1Char(' ')
                             + entry.note).toLower();
        if (!needle.isEmpty() && !hay.contains(needle)) continue;

        auto* button = new QPushButton(this);
        button->setObjectName(QStringLiteral("symbolButton"));
        button->setText(QStringLiteral("%1  %2\n%3").arg(entry.glyph, entry.latex, entry.note));
        button->setToolTip(QStringLiteral("%1 · %2").arg(entry.latex, entry.note));
        button->setWhatsThis(QStringLiteral("%1：%2").arg(entry.latex, entry.note));
        button->setMinimumHeight(52);
        button->setStyleSheet(QStringLiteral(
            "text-align:left; padding:6px 8px; line-height:120%;"));
        const QString latex = entry.latex;
        connect(button, &QPushButton::clicked, this, [this, latex]() {
            emit symbolSelected(latex);
        });
        m_grid->addWidget(button, row, col);
        if (++col >= 3) { col = 0; ++row; }
    }
}

} // namespace paper
