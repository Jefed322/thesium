#include "SymbolPanel.h"

#include <QComboBox>
#include <QGridLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace paper {

SymbolPanel::SymbolPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("symbolPanel"));
    auto* root = new QVBoxLayout(this);
    m_category = new QComboBox(this);
    m_category->setObjectName(QStringLiteral("symbolCategory"));
    m_category->addItems(categories());
    root->addWidget(m_category);

    m_grid = new QGridLayout();
    m_grid->setObjectName(QStringLiteral("symbolGrid"));
    root->addLayout(m_grid);
    connect(m_category, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SymbolPanel::rebuildGrid);
    rebuildGrid(0);
}

QStringList SymbolPanel::categories() {
    return {QStringLiteral("数学"), QStringLiteral("希腊字母"),
            QStringLiteral("箭头"), QStringLiteral("常用")};
}

QStringList SymbolPanel::symbols(const QString& category) {
    if (category == QStringLiteral("希腊字母")) {
        return {QStringLiteral("\\alpha"), QStringLiteral("\\beta"), QStringLiteral("\\gamma"),
                QStringLiteral("\\delta"), QStringLiteral("\\lambda"), QStringLiteral("\\mu"),
                QStringLiteral("\\pi"), QStringLiteral("\\sigma"), QStringLiteral("\\omega")};
    }
    if (category == QStringLiteral("箭头")) {
        return {QStringLiteral("\\rightarrow"), QStringLiteral("\\leftarrow"),
                QStringLiteral("\\Rightarrow"), QStringLiteral("\\leftrightarrow"),
                QStringLiteral("\\mapsto")};
    }
    if (category == QStringLiteral("常用")) {
        return {QStringLiteral("\\cite{}"), QStringLiteral("\\ref{}"), QStringLiteral("\\label{}"),
                QStringLiteral("\\textbf{}"), QStringLiteral("\\emph{}"), QStringLiteral("\\frac{}{}")};
    }
    return {QStringLiteral("\\sum"), QStringLiteral("\\int"), QStringLiteral("\\infty"),
            QStringLiteral("\\leq"), QStringLiteral("\\geq"), QStringLiteral("\\neq"),
            QStringLiteral("\\times"), QStringLiteral("\\cdot"), QStringLiteral("\\sqrt{}")};
}

void SymbolPanel::rebuildGrid(int index) {
    while (m_grid->count() > 0) {
        QLayoutItem* item = m_grid->takeAt(0);
        if (item->widget()) delete item->widget();
        delete item;
    }
    const QStringList items = symbols(index >= 0 && index < categories().size()
                                          ? categories().at(index) : categories().first());
    for (int i = 0; i < items.size(); ++i) {
        auto* button = new QPushButton(items.at(i), this);
        button->setObjectName(QStringLiteral("symbolButton"));
        const QString latex = items.at(i);
        connect(button, &QPushButton::clicked, this, [this, latex]() {
            emit symbolSelected(latex);
        });
        m_grid->addWidget(button, i / 3, i % 3);
    }
}

} // namespace paper
