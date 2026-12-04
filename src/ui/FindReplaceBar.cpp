#include "FindReplaceBar.h"

#include <QCheckBox>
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

    auto* optionRow = new QHBoxLayout;
    m_regex = new QCheckBox(QStringLiteral("正则"), this);
    m_regex->setObjectName(QStringLiteral("findOptionRegex"));
    m_case = new QCheckBox(QStringLiteral("区分大小写"), this);
    m_case->setObjectName(QStringLiteral("findOptionCase"));
    m_wholeWord = new QCheckBox(QStringLiteral("全字匹配"), this);
    m_wholeWord->setObjectName(QStringLiteral("findOptionWholeWord"));
    optionRow->addWidget(m_regex);
    optionRow->addWidget(m_case);
    optionRow->addWidget(m_wholeWord);
    optionRow->addStretch(1);
    root->addLayout(optionRow);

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

    connect(m_find, &QLineEdit::returnPressed, this, [this]() { emitFind(false); });
    connect(m_replace, &QLineEdit::returnPressed, this, [this]() {
        emit replaceRequested(m_find->text(), m_replace->text());
    });
    connect(m_prev, &QPushButton::clicked, this, [this]() { emitFind(true); });
    connect(m_next, &QPushButton::clicked, this, [this]() { emitFind(false); });
    connect(replace, &QPushButton::clicked, this, [this]() {
        emit replaceRequested(m_find->text(), m_replace->text());
    });
    connect(replaceAll, &QPushButton::clicked, this, [this]() { emitReplaceAll(); });
    connect(close, &QPushButton::clicked, this, &FindReplaceBar::closeRequested);
}

FindReplaceOptions FindReplaceBar::options() const {
    FindReplaceOptions options;
    options.useRegex = m_regex && m_regex->isChecked();
    options.caseSensitive = m_case && m_case->isChecked();
    options.wholeWord = m_wholeWord && m_wholeWord->isChecked();
    return options;
}

void FindReplaceBar::setOptions(const FindReplaceOptions& options) {
    if (m_regex) m_regex->setChecked(options.useRegex);
    if (m_case) m_case->setChecked(options.caseSensitive);
    if (m_wholeWord) m_wholeWord->setChecked(options.wholeWord);
}

QString FindReplaceBar::replaceAllInText(const QString& text, const QString& find,
                                         const QString& replacement,
                                         const FindReplaceOptions& options) {
    return FindReplaceHelper::replaceAll(text, find, replacement, options);
}

void FindReplaceBar::emitFind(bool backward) {
    emit findRequested(m_find->text(), backward);
    emit findRequestedWithOptions(m_find->text(), backward, options());
}

void FindReplaceBar::emitReplaceAll() {
    emit replaceAllRequested(m_find->text(), m_replace->text());
    emit replaceAllRequestedWithOptions(m_find->text(), m_replace->text(), options());
}

} // namespace paper
