#include "FindReplaceBar.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace paper {

FindReplaceBar::FindReplaceBar(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("findReplaceBar"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(2);

    auto* findRow = new QHBoxLayout;
    m_find = new QLineEdit(this);
    m_find->setObjectName(QStringLiteral("visualFindInput"));
    m_find->setPlaceholderText(QStringLiteral("查找"));
    m_find->setClearButtonEnabled(true);
    m_prev = new QPushButton(QStringLiteral("↑"), this);
    m_prev->setToolTip(QStringLiteral("上一个"));
    m_next = new QPushButton(QStringLiteral("↓"), this);
    m_next->setToolTip(QStringLiteral("下一个"));
    auto* close = new QPushButton(QStringLiteral("×"), this);
    close->setToolTip(QStringLiteral("关闭查找栏"));
    findRow->addWidget(m_find);
    findRow->addWidget(m_prev);
    findRow->addWidget(m_next);
    findRow->addWidget(close);
    root->addLayout(findRow);

    auto* replaceRow = new QHBoxLayout;
    m_replace = new QLineEdit(this);
    m_replace->setObjectName(QStringLiteral("visualReplaceInput"));
    m_replace->setPlaceholderText(QStringLiteral("替换为"));
    auto* replace = new QPushButton(QStringLiteral("替换"), this);
    auto* replaceAll = new QPushButton(QStringLiteral("全部替换"), this);
    replaceRow->addWidget(m_replace);
    replaceRow->addWidget(replace);
    replaceRow->addWidget(replaceAll);
    root->addLayout(replaceRow);

    connect(m_find, &QLineEdit::returnPressed, this, [this]() {
        emit findRequested(m_find->text(), false);
    });
    connect(m_replace, &QLineEdit::returnPressed, this, [this]() {
        emit replaceRequested(m_find->text(), m_replace->text());
    });
    connect(m_prev, &QPushButton::clicked, this, [this]() {
        emit findRequested(m_find->text(), true);
    });
    connect(m_next, &QPushButton::clicked, this, [this]() {
        emit findRequested(m_find->text(), false);
    });
    connect(replace, &QPushButton::clicked, this, [this]() {
        emit replaceRequested(m_find->text(), m_replace->text());
    });
    connect(replaceAll, &QPushButton::clicked, this, [this]() {
        emit replaceAllRequested(m_find->text(), m_replace->text());
    });
    connect(close, &QPushButton::clicked, this, &FindReplaceBar::closeRequested);
}

} // namespace paper
