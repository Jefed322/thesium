#include "BibToolsDialog.h"

#include "BibSync.h"
#include "BibValidator.h"
#include "CitationService.h"
#include "LibraryGroups.h"
#include "LocalLibrary.h"
#include "SmartGroup.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QUuid>
#include <QVBoxLayout>

namespace paper {

namespace {

struct FieldChoice { const char* label; PaperStudio::Bib::QueryField value; };
struct IntChoice { const char* label; int value; };

const FieldChoice kQueryFields[] = {
    {"全部字段", PaperStudio::Bib::QueryField::Any},
    {"题名", PaperStudio::Bib::QueryField::Title},
    {"作者", PaperStudio::Bib::QueryField::Author},
    {"年份", PaperStudio::Bib::QueryField::Year},
    {"期刊", PaperStudio::Bib::QueryField::Journal},
    {"关键词", PaperStudio::Bib::QueryField::Keywords},
    {"摘要", PaperStudio::Bib::QueryField::Abstract},
    {"引用键", PaperStudio::Bib::QueryField::Key},
    {"DOI", PaperStudio::Bib::QueryField::Doi},
    {"笔记", PaperStudio::Bib::QueryField::Notes},
    {"标签", PaperStudio::Bib::QueryField::Tags}
};

const IntChoice kMatchModes[] = {
    {"全部短语（AND）", static_cast<int>(PaperStudio::Bib::MatchMode::All)},
    {"任一短语（OR）", static_cast<int>(PaperStudio::Bib::MatchMode::Any)},
    {"整体短语", static_cast<int>(PaperStudio::Bib::MatchMode::Phrase)}
};

const IntChoice kReadFilters[] = {
    {"不限", static_cast<int>(PaperStudio::Bib::ReadFilter::Any)},
    {"仅已读", static_cast<int>(PaperStudio::Bib::ReadFilter::Read)},
    {"仅未读", static_cast<int>(PaperStudio::Bib::ReadFilter::Unread)}
};

const IntChoice kSortFields[] = {
    {"相关度", static_cast<int>(PaperStudio::Bib::SortField::Relevance)},
    {"题名", static_cast<int>(PaperStudio::Bib::SortField::Title)},
    {"作者", static_cast<int>(PaperStudio::Bib::SortField::Author)},
    {"年份", static_cast<int>(PaperStudio::Bib::SortField::Year)},
    {"期刊", static_cast<int>(PaperStudio::Bib::SortField::Journal)},
    {"星级", static_cast<int>(PaperStudio::Bib::SortField::Rating)},
    {"引用键", static_cast<int>(PaperStudio::Bib::SortField::Key)}
};

const IntChoice kOrders[] = {
    {"升序", static_cast<int>(Qt::AscendingOrder)},
    {"降序", static_cast<int>(Qt::DescendingOrder)}
};

struct NamedChoice { const char* label; const char* id; };

const NamedChoice kSmartFields[] = {
    {"题名", PaperStudio::Bib::SmartField::Title},
    {"作者", PaperStudio::Bib::SmartField::Author},
    {"年份", PaperStudio::Bib::SmartField::Year},
    {"期刊", PaperStudio::Bib::SmartField::Journal},
    {"关键词", PaperStudio::Bib::SmartField::Keywords},
    {"摘要", PaperStudio::Bib::SmartField::Abstract},
    {"引用键", PaperStudio::Bib::SmartField::Key},
    {"DOI", PaperStudio::Bib::SmartField::Doi},
    {"笔记", PaperStudio::Bib::SmartField::Notes},
    {"标签", PaperStudio::Bib::SmartField::Tags},
    {"星级", PaperStudio::Bib::SmartField::Rating},
    {"已读", PaperStudio::Bib::SmartField::Read},
    {"附件", PaperStudio::Bib::SmartField::Attachment}
};

const NamedChoice kSmartOps[] = {
    {"包含", PaperStudio::Bib::SmartOp::Contains},
    {"不包含", PaperStudio::Bib::SmartOp::NotContains},
    {"等于", PaperStudio::Bib::SmartOp::Equals},
    {"开头是", PaperStudio::Bib::SmartOp::StartsWith},
    {"结尾是", PaperStudio::Bib::SmartOp::EndsWith},
    {"大于", PaperStudio::Bib::SmartOp::Greater},
    {"小于", PaperStudio::Bib::SmartOp::Less},
    {"大于等于", PaperStudio::Bib::SmartOp::GreaterEqual},
    {"小于等于", PaperStudio::Bib::SmartOp::LessEqual},
    {"为空", PaperStudio::Bib::SmartOp::IsEmpty},
    {"不为空", PaperStudio::Bib::SmartOp::NotEmpty}
};

void fillCombo(QComboBox* combo, const IntChoice* choices, int count) {
    for (int i = 0; i < count; ++i) {
        combo->addItem(QString::fromUtf8(choices[i].label), choices[i].value);
    }
}

template <int N>
void fillCombo(QComboBox* combo, const IntChoice (&choices)[N]) {
    fillCombo(combo, choices, N);
}

} // namespace

BibToolsDialog::BibToolsDialog(PaperStudio::Bib::LocalLibrary* library,
                               const QString& sourceText,
                               const QString& styleId,
                               int initialTab,
                               QWidget* parent)
    : QDialog(parent), m_library(library), m_sourceText(sourceText), m_styleId(styleId) {
    setWindowTitle(QStringLiteral("文献工具"));
    resize(760, 560);

    auto* root = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("bibToolsTabs"));
    m_tabs->addTab(buildSearchTab(), QStringLiteral("高级检索"));
    m_tabs->addTab(buildSmartGroupTab(), QStringLiteral("智能分组"));
    m_tabs->addTab(buildSyncTab(), QStringLiteral("同步与校验"));
    m_tabs->addTab(buildPreviewTab(), QStringLiteral("参考文献预览"));
    root->addWidget(m_tabs, 1);

    auto* closeRow = new QHBoxLayout;
    closeRow->addStretch(1);
    auto* closeButton = new QPushButton(QStringLiteral("关闭"), this);
    closeButton->setObjectName(QStringLiteral("bibToolsClose"));
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    closeRow->addWidget(closeButton);
    root->addLayout(closeRow);

    if (initialTab >= 0 && initialTab < m_tabs->count()) m_tabs->setCurrentIndex(initialTab);
    refreshGroupList();
    refreshExternalState();
    refreshPreview();
}

// ---------------- 高级检索 ----------------

QWidget* BibToolsDialog::buildSearchTab() {
    auto* page = new QWidget(this);
    auto* root = new QVBoxLayout(page);

    auto* keywordForm = new QFormLayout;
    m_phrasesEdit = new QLineEdit(page);
    m_phrasesEdit->setObjectName(QStringLiteral("bibQueryPhrases"));
    m_phrasesEdit->setPlaceholderText(
        QStringLiteral("支持 author:smith、year:2020、tag:待精读 与 \"精确短语\""));
    m_matchMode = new QComboBox(page);
    m_matchMode->setObjectName(QStringLiteral("bibQueryMatchMode"));
    fillCombo(m_matchMode, kMatchModes);
    m_field = new QComboBox(page);
    m_field->setObjectName(QStringLiteral("bibQueryField"));
    for (const auto& c : kQueryFields) {
        m_field->addItem(QString::fromUtf8(c.label), static_cast<int>(c.value));
    }
    m_caseSensitive = new QCheckBox(QStringLiteral("区分大小写"), page);
    m_caseSensitive->setObjectName(QStringLiteral("bibQueryCaseSensitive"));
    keywordForm->addRow(QStringLiteral("关键词"), m_phrasesEdit);
    keywordForm->addRow(QStringLiteral("匹配方式"), m_matchMode);
    keywordForm->addRow(QStringLiteral("检索字段"), m_field);
    keywordForm->addRow(QString(), m_caseSensitive);
    root->addLayout(keywordForm);

    auto* filterForm = new QFormLayout;
    m_groupFilter = new QComboBox(page);
    m_groupFilter->setObjectName(QStringLiteral("bibQueryGroup"));
    m_groupFilter->addItem(QStringLiteral("不限"), QString());
    m_groupFilter->addItem(QStringLiteral("未分组"), QStringLiteral("__ungrouped__"));
    if (m_library) {
        for (const auto& node : m_library->groups().nodes()) {
            m_groupFilter->addItem(node.name.isEmpty() ? node.id : node.name, node.id);
        }
    }
    m_tagsEdit = new QLineEdit(page);
    m_tagsEdit->setObjectName(QStringLiteral("bibQueryTags"));
    m_tagsEdit->setPlaceholderText(QStringLiteral("逗号分隔，需同时包含全部标签"));
    m_minRating = new QSpinBox(page);
    m_minRating->setObjectName(QStringLiteral("bibQueryMinRating"));
    m_minRating->setRange(0, 5);
    m_readFilter = new QComboBox(page);
    m_readFilter->setObjectName(QStringLiteral("bibQueryRead"));
    fillCombo(m_readFilter, kReadFilters);

    auto* yearRow = new QHBoxLayout;
    m_yearFrom = new QSpinBox(page);
    m_yearFrom->setObjectName(QStringLiteral("bibQueryYearFrom"));
    m_yearFrom->setRange(0, 9999);
    m_yearFrom->setSpecialValueText(QStringLiteral("不限"));
    m_yearTo = new QSpinBox(page);
    m_yearTo->setObjectName(QStringLiteral("bibQueryYearTo"));
    m_yearTo->setRange(0, 9999);
    m_yearTo->setSpecialValueText(QStringLiteral("不限"));
    yearRow->addWidget(m_yearFrom);
    yearRow->addWidget(new QLabel(QStringLiteral("至"), page));
    yearRow->addWidget(m_yearTo);
    yearRow->addStretch(1);

    m_requireAttachment = new QCheckBox(QStringLiteral("仅含附件"), page);
    m_requireAttachment->setObjectName(QStringLiteral("bibQueryRequireAttachment"));
    m_onlyTrashed = new QCheckBox(QStringLiteral("仅回收站"), page);
    m_onlyTrashed->setObjectName(QStringLiteral("bibQueryOnlyTrashed"));
    auto* flagRow = new QHBoxLayout;
    flagRow->addWidget(m_requireAttachment);
    flagRow->addWidget(m_onlyTrashed);
    flagRow->addStretch(1);

    m_sort = new QComboBox(page);
    m_sort->setObjectName(QStringLiteral("bibQuerySort"));
    fillCombo(m_sort, kSortFields);
    m_order = new QComboBox(page);
    m_order->setObjectName(QStringLiteral("bibQueryOrder"));
    fillCombo(m_order, kOrders);

    filterForm->addRow(QStringLiteral("分组"), m_groupFilter);
    filterForm->addRow(QStringLiteral("标签"), m_tagsEdit);
    filterForm->addRow(QStringLiteral("星级下限"), m_minRating);
    filterForm->addRow(QStringLiteral("已读状态"), m_readFilter);
    filterForm->addRow(QStringLiteral("年份区间"), yearRow);
    filterForm->addRow(QString(), flagRow);
    filterForm->addRow(QStringLiteral("排序"), m_sort);
    filterForm->addRow(QStringLiteral("顺序"), m_order);
    root->addLayout(filterForm);

    m_querySummary = new QLabel(QStringLiteral("设置条件后点击「应用到文献面板」"), page);
    m_querySummary->setObjectName(QStringLiteral("bibQuerySummary"));
    m_querySummary->setWordWrap(true);
    root->addWidget(m_querySummary);

    auto* buttons = new QHBoxLayout;
    auto* applyButton = new QPushButton(QStringLiteral("应用到文献面板"), this);
    applyButton->setObjectName(QStringLiteral("bibQueryApply"));
    connect(applyButton, &QPushButton::clicked, this, [this]() {
        applyQuery();
        accept();
    });
    auto* resetButton = new QPushButton(QStringLiteral("重置"), this);
    resetButton->setObjectName(QStringLiteral("bibQueryReset"));
    connect(resetButton, &QPushButton::clicked, this, &BibToolsDialog::onResetQuery);
    buttons->addWidget(applyButton);
    buttons->addWidget(resetButton);
    buttons->addStretch(1);
    root->addLayout(buttons);
    root->addStretch(1);
    return page;
}

PaperStudio::Bib::LibraryQuery BibToolsDialog::buildQuery() const {
    using namespace PaperStudio::Bib;
    LibraryQuery q = LibraryQuery::fromText(m_phrasesEdit->text());
    q.mode = static_cast<MatchMode>(m_matchMode->currentData().toInt());
    if (q.mode == MatchMode::Phrase) {
        const QString phrase = m_phrasesEdit->text().trimmed();
        q.phrases = phrase.isEmpty() ? QStringList{} : QStringList{phrase};
    }
    q.field = static_cast<QueryField>(m_field->currentData().toInt());
    q.caseSensitive = m_caseSensitive->isChecked();
    q.groupId = m_groupFilter->currentData().toString();
    QStringList tags;
    const QStringList parts = m_tagsEdit->text().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const QString tag = part.trimmed();
        if (!tag.isEmpty()) tags << tag;
    }
    q.tags = tags;
    q.minRating = m_minRating->value();
    q.read = static_cast<ReadFilter>(m_readFilter->currentData().toInt());
    q.yearFrom = m_yearFrom->value();
    q.yearTo = m_yearTo->value();
    q.requireAttachment = m_requireAttachment->isChecked();
    q.onlyTrashed = m_onlyTrashed->isChecked();
    q.sort = static_cast<SortField>(m_sort->currentData().toInt());
    q.order = static_cast<Qt::SortOrder>(m_order->currentData().toInt());
    return q;
}

void BibToolsDialog::applyQuery() {
    if (!m_library) return;
    const PaperStudio::Bib::LibraryQuery q = buildQuery();
    const QList<PaperStudio::Bib::BibEntry> hits = m_library->query(q);
    QStringList keys;
    for (const auto& entry : hits) keys << entry.key;
    m_lastKeys = keys;
    const QString summary = QStringLiteral("高级检索命中 %1 条").arg(keys.size());
    m_querySummary->setText(summary + QStringLiteral("（结果已回显到文献面板）"));
    Q_EMIT queryAccepted(keys, summary);
}

void BibToolsDialog::onResetQuery() {
    m_phrasesEdit->clear();
    m_matchMode->setCurrentIndex(0);
    m_field->setCurrentIndex(0);
    m_caseSensitive->setChecked(false);
    m_groupFilter->setCurrentIndex(0);
    m_tagsEdit->clear();
    m_minRating->setValue(0);
    m_readFilter->setCurrentIndex(0);
    m_yearFrom->setValue(0);
    m_yearTo->setValue(0);
    m_requireAttachment->setChecked(false);
    m_onlyTrashed->setChecked(false);
    m_sort->setCurrentIndex(0);
    m_order->setCurrentIndex(0);
    m_querySummary->setText(QStringLiteral("条件已重置"));
}

// ---------------- 智能分组 ----------------

QWidget* BibToolsDialog::buildSmartGroupTab() {
    using namespace PaperStudio::Bib;
    auto* page = new QWidget(this);
    auto* root = new QHBoxLayout(page);

    auto* left = new QVBoxLayout;
    left->addWidget(new QLabel(QStringLiteral("已保存的智能分组"), page));
    m_groupList = new QListWidget(page);
    m_groupList->setObjectName(QStringLiteral("bibSmartGroupList"));
    connect(m_groupList, &QListWidget::currentItemChanged,
            this, [this]() { onGroupSelectionChanged(); });
    left->addWidget(m_groupList, 1);
    auto* newButton = new QPushButton(QStringLiteral("新建"), page);
    newButton->setObjectName(QStringLiteral("bibSmartGroupNew"));
    connect(newButton, &QPushButton::clicked, this, [this]() {
        m_editingGroupId.clear();
        m_groupList->clearSelection();
        m_groupName->clear();
        m_groupJoin->setCurrentIndex(0);
        m_rulesTable->setRowCount(0);
        onAddRule();
        m_groupHint->setText(QStringLiteral("新建分组：填写名称与规则后保存"));
    });
    auto* deleteButton = new QPushButton(QStringLiteral("删除所选"), page);
    deleteButton->setObjectName(QStringLiteral("bibSmartGroupDelete"));
    connect(deleteButton, &QPushButton::clicked, this, &BibToolsDialog::onDeleteSmartGroup);
    left->addWidget(newButton);
    left->addWidget(deleteButton);
    root->addLayout(left, 1);

    auto* right = new QVBoxLayout;
    auto* form = new QFormLayout;
    m_groupName = new QLineEdit(page);
    m_groupName->setObjectName(QStringLiteral("bibSmartGroupName"));
    m_groupName->setPlaceholderText(QStringLiteral("例如：近五年高星级文献"));
    m_groupJoin = new QComboBox(page);
    m_groupJoin->setObjectName(QStringLiteral("bibSmartGroupJoin"));
    m_groupJoin->addItem(QStringLiteral("满足全部规则（AND）"), static_cast<int>(SmartJoin::All));
    m_groupJoin->addItem(QStringLiteral("满足任一规则（OR）"), static_cast<int>(SmartJoin::Any));
    form->addRow(QStringLiteral("名称"), m_groupName);
    form->addRow(QStringLiteral("组合"), m_groupJoin);
    right->addLayout(form);

    right->addWidget(new QLabel(QStringLiteral("规则（字段 / 运算符 / 比较值）"), page));
    m_rulesTable = new QTableWidget(0, 3, page);
    m_rulesTable->setObjectName(QStringLiteral("bibSmartGroupRules"));
    m_rulesTable->setHorizontalHeaderLabels(
        {QStringLiteral("字段"), QStringLiteral("运算符"), QStringLiteral("比较值")});
    m_rulesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_rulesTable->verticalHeader()->setVisible(false);
    right->addWidget(m_rulesTable, 1);

    auto* ruleButtons = new QHBoxLayout;
    auto* addRule = new QPushButton(QStringLiteral("添加规则"), page);
    addRule->setObjectName(QStringLiteral("bibSmartGroupAddRule"));
    connect(addRule, &QPushButton::clicked, this, &BibToolsDialog::onAddRule);
    auto* removeRule = new QPushButton(QStringLiteral("删除规则"), page);
    removeRule->setObjectName(QStringLiteral("bibSmartGroupRemoveRule"));
    connect(removeRule, &QPushButton::clicked, this, &BibToolsDialog::onRemoveRule);
    ruleButtons->addWidget(addRule);
    ruleButtons->addWidget(removeRule);
    ruleButtons->addStretch(1);
    right->addLayout(ruleButtons);

    m_groupHint = new QLabel(QStringLiteral("选择左侧分组可编辑，点「新建」可创建新分组"), page);
    m_groupHint->setObjectName(QStringLiteral("bibSmartGroupHint"));
    m_groupHint->setWordWrap(true);
    right->addWidget(m_groupHint);

    auto* saveButton = new QPushButton(QStringLiteral("保存智能分组"), page);
    saveButton->setObjectName(QStringLiteral("bibSmartGroupSave"));
    connect(saveButton, &QPushButton::clicked, this, &BibToolsDialog::saveSmartGroup);
    right->addWidget(saveButton);
    root->addLayout(right, 3);
    return page;
}

void BibToolsDialog::onAddRule() {
    using namespace PaperStudio::Bib;
    const int row = m_rulesTable->rowCount();
    m_rulesTable->insertRow(row);

    auto* fieldCombo = new QComboBox(m_rulesTable);
    for (const auto& c : kSmartFields) {
        fieldCombo->addItem(QString::fromUtf8(c.label), QLatin1String(c.id));
    }
    auto* opCombo = new QComboBox(m_rulesTable);
    for (const auto& c : kSmartOps) {
        opCombo->addItem(QString::fromUtf8(c.label), QLatin1String(c.id));
    }
    m_rulesTable->setCellWidget(row, 0, fieldCombo);
    m_rulesTable->setCellWidget(row, 1, opCombo);
    m_rulesTable->setItem(row, 2, new QTableWidgetItem(QString()));
}

void BibToolsDialog::onRemoveRule() {
    const int row = m_rulesTable->currentRow();
    if (row >= 0) m_rulesTable->removeRow(row);
}

QList<PaperStudio::Bib::SmartRule> BibToolsDialog::collectRules(QString* error) const {
    using namespace PaperStudio::Bib;
    QList<SmartRule> rules;
    for (int row = 0; row < m_rulesTable->rowCount(); ++row) {
        auto* fieldCombo = qobject_cast<QComboBox*>(m_rulesTable->cellWidget(row, 0));
        auto* opCombo = qobject_cast<QComboBox*>(m_rulesTable->cellWidget(row, 1));
        QTableWidgetItem* valueItem = m_rulesTable->item(row, 2);
        SmartRule rule;
        rule.field = fieldCombo ? fieldCombo->currentData().toString()
                                : QString::fromLatin1(SmartField::Title);
        rule.op = opCombo ? opCombo->currentData().toString()
                          : QString::fromLatin1(SmartOp::Contains);
        rule.value = valueItem ? valueItem->text() : QString();
        QString ruleError;
        if (!rule.isValid(&ruleError)) {
            if (error) *error = QStringLiteral("第 %1 行：%2").arg(row + 1).arg(ruleError);
            return {};
        }
        rules << rule;
    }
    if (rules.isEmpty() && error) *error = QStringLiteral("智能分组至少需要一条规则");
    return rules;
}

void BibToolsDialog::refreshGroupList() {
    if (!m_groupList || !m_library) return;
    const QString previous = m_editingGroupId;
    m_groupList->clear();
    const auto entries = m_library->allIncludingTrashed();
    for (const auto& group : m_library->smartGroups().groups()) {
        const int count = m_library->smartGroups().keysOf(group.id, entries).size();
        auto* item = new QListWidgetItem(
            QStringLiteral("%1（命中 %2 条）").arg(group.name).arg(count), m_groupList);
        item->setData(Qt::UserRole, group.id);
        item->setToolTip(group.describe());
        if (group.id == previous) m_groupList->setCurrentItem(item);
    }
    if (m_groupList->count() == 0) {
        auto* hint = new QListWidgetItem(QStringLiteral("（暂无智能分组）"), m_groupList);
        hint->setFlags(hint->flags() & ~Qt::ItemIsSelectable);
    }
}

void BibToolsDialog::loadGroupIntoEditor(const QString& id) {
    if (!m_library || id.isEmpty()) return;
    const auto group = m_library->smartGroups().find(id);
    if (group.id != id) return;
    m_groupName->setText(group.name);
    m_groupJoin->setCurrentIndex(group.join == PaperStudio::Bib::SmartJoin::Any ? 1 : 0);
    m_rulesTable->setRowCount(0);
    for (const auto& rule : group.rules) {
        onAddRule();
        const int row = m_rulesTable->rowCount() - 1;
        auto* fieldCombo = qobject_cast<QComboBox*>(m_rulesTable->cellWidget(row, 0));
        auto* opCombo = qobject_cast<QComboBox*>(m_rulesTable->cellWidget(row, 1));
        if (fieldCombo) fieldCombo->setCurrentIndex(fieldCombo->findData(rule.field));
        if (opCombo) opCombo->setCurrentIndex(opCombo->findData(rule.op));
        if (auto* valueItem = m_rulesTable->item(row, 2)) valueItem->setText(rule.value);
    }
    m_groupHint->setText(QStringLiteral("正在编辑「%1」，修改后点保存").arg(group.name));
}

void BibToolsDialog::onGroupSelectionChanged() {
    auto* item = m_groupList->currentItem();
    if (!item) {
        m_editingGroupId.clear();
        return;
    }
    m_editingGroupId = item->data(Qt::UserRole).toString();
    if (m_editingGroupId.isEmpty()) return;
    loadGroupIntoEditor(m_editingGroupId);
}

void BibToolsDialog::saveSmartGroup() {
    using namespace PaperStudio::Bib;
    if (!m_library) return;
    const QString name = m_groupName->text().trimmed();
    if (name.isEmpty()) {
        m_groupHint->setText(QStringLiteral("请先填写智能分组名称"));
        return;
    }
    QString error;
    const QList<SmartRule> rules = collectRules(&error);
    if (!error.isEmpty() || rules.isEmpty()) {
        m_groupHint->setText(error.isEmpty() ? QStringLiteral("规则无效") : error);
        return;
    }
    SmartGroup group;
    group.id = m_editingGroupId.isEmpty()
        ? QUuid::createUuid().toString(QUuid::WithoutBraces) : m_editingGroupId;
    group.name = name;
    group.join = static_cast<SmartJoin>(m_groupJoin->currentData().toInt());
    group.rules = rules;

    SmartGroupSet set = m_library->smartGroups();
    if (!set.add(group, &error)) {
        m_groupHint->setText(error);
        return;
    }
    m_library->setSmartGroups(set);
    QString saveError;
    const bool saved = m_library->saveChecked(&saveError);
    m_editingGroupId.clear();
    m_groupList->clearSelection();
    m_groupName->clear();
    m_rulesTable->setRowCount(0);
    refreshGroupList();
    m_groupHint->setText(saved
        ? QStringLiteral("已保存「%1」并写入旁车元数据").arg(name)
        : QStringLiteral("已更新内存中的「%1」，但保存失败：%2").arg(name, saveError));
    Q_EMIT smartGroupsChanged();
}

void BibToolsDialog::onDeleteSmartGroup() {
    using namespace PaperStudio::Bib;
    if (!m_library) return;
    auto* item = m_groupList->currentItem();
    if (!item) return;
    const QString id = item->data(Qt::UserRole).toString();
    if (id.isEmpty()) return;
    SmartGroupSet set = m_library->smartGroups();
    if (!set.remove(id)) return;
    m_library->setSmartGroups(set);
    QString saveError;
    m_library->saveChecked(&saveError);
    m_editingGroupId.clear();
    m_groupName->clear();
    m_rulesTable->setRowCount(0);
    refreshGroupList();
    m_groupHint->setText(QStringLiteral("已删除所选智能分组"));
    Q_EMIT smartGroupsChanged();
}

// ---------------- 同步与校验 ----------------

QWidget* BibToolsDialog::buildSyncTab() {
    using namespace PaperStudio::Bib;
    auto* page = new QWidget(this);
    auto* root = new QVBoxLayout(page);

    m_externalState = new QLabel(page);
    m_externalState->setObjectName(QStringLiteral("bibSyncExternalState"));
    m_externalState->setWordWrap(true);
    root->addWidget(m_externalState);

    auto* syncButtons = new QHBoxLayout;
    auto* detectButton = new QPushButton(QStringLiteral("重新检测"), page);
    detectButton->setObjectName(QStringLiteral("bibSyncDetect"));
    connect(detectButton, &QPushButton::clicked,
            this, &BibToolsDialog::onDetectExternalChange);
    auto* mergeButton = new QPushButton(QStringLiteral("合并外部改动"), page);
    mergeButton->setObjectName(QStringLiteral("bibSyncMerge"));
    mergeButton->setToolTip(
        QStringLiteral("以库载入时的快照为共同祖先做三方合并；冲突条目一律保留内存版本并列出"));
    connect(mergeButton, &QPushButton::clicked, this, &BibToolsDialog::onMergeExternal);
    syncButtons->addWidget(detectButton);
    syncButtons->addWidget(mergeButton);
    syncButtons->addStretch(1);
    root->addLayout(syncButtons);

    m_syncReport = new QTextBrowser(page);
    m_syncReport->setObjectName(QStringLiteral("bibSyncReport"));
    root->addWidget(m_syncReport, 1);

    auto* validateBar = new QHBoxLayout;
    validateBar->addWidget(new QLabel(QStringLiteral("全库体检（逐条校验引用键/DOI/年份/页码/类型/附件）"), page));
    auto* validateButton = new QPushButton(QStringLiteral("开始体检"), page);
    validateButton->setObjectName(QStringLiteral("bibValidateAll"));
    connect(validateButton, &QPushButton::clicked, this, &BibToolsDialog::validateAll);
    validateBar->addWidget(validateButton);
    validateBar->addStretch(1);
    root->addLayout(validateBar);

    m_validationList = new QListWidget(page);
    m_validationList->setObjectName(QStringLiteral("bibValidationList"));
    root->addWidget(m_validationList, 1);
    return page;
}

void BibToolsDialog::refreshExternalState() {
    if (!m_externalState || !m_library) return;
    const QString change = PaperStudio::Bib::externalChangeName(m_library->externalChange());
    m_externalState->setText(
        QStringLiteral("文献库文件：%1\n外部变更状态：%2")
            .arg(m_library->bibPath(), change));
}

void BibToolsDialog::onDetectExternalChange() {
    refreshExternalState();
    m_syncReport->setPlainText(
        QStringLiteral("已重新检测：%1\n若状态不是「无变更」，可点击「合并外部改动」执行三方合并。")
            .arg(PaperStudio::Bib::externalChangeName(
                m_library ? m_library->externalChange()
                          : PaperStudio::Bib::ExternalChange::Unknown)));
}

void BibToolsDialog::onMergeExternal() {
    using namespace PaperStudio::Bib;
    if (!m_library) return;
    QString error;
    const MergeReport report = m_library->mergeExternal(&error);
    QString text;
    if (!error.isEmpty()) {
        text = QStringLiteral("合并失败：%1").arg(error);
    } else {
        text = QStringLiteral("合并完成：%1").arg(report.summary());
        if (!report.conflicts.isEmpty()) {
            text += QStringLiteral("\n\n冲突明细（这些条目已保留内存版本）：");
            for (const auto& conflict : report.conflicts) {
                text += QStringLiteral("\n· [%1] %2：%3")
                            .arg(conflictKindName(conflict.kind), conflict.key, conflict.detail);
            }
        }
        QString saveError;
        if (m_library->saveChecked(&saveError)) {
            text += QStringLiteral("\n\n合并结果已写回文献库。");
        } else {
            text += QStringLiteral("\n\n写回失败：%1").arg(saveError);
        }
        refreshExternalState();
        Q_EMIT libraryMutated();
    }
    m_syncReport->setPlainText(text);
}

void BibToolsDialog::validateAll() {
    if (!m_library || !m_validationList) return;
    m_validationList->clear();
    const auto issues = m_library->validateAll(true);
    for (const auto& issue : issues) {
        m_validationList->addItem(
            QStringLiteral("%1 — %2").arg(issue.first, issue.second));
    }
    if (issues.isEmpty()) {
        m_validationList->addItem(QStringLiteral("全库体检通过：未发现问题"));
    } else {
        m_syncReport->setPlainText(
            QStringLiteral("全库体检发现 %1 条存在提示/警告/错误的文献，见下方清单。")
                .arg(issues.size()));
    }
}

// ---------------- 参考文献预览 ----------------

QWidget* BibToolsDialog::buildPreviewTab() {
    auto* page = new QWidget(this);
    auto* root = new QVBoxLayout(page);

    m_previewStatus = new QLabel(page);
    m_previewStatus->setObjectName(QStringLiteral("bibPreviewStatus"));
    m_previewStatus->setWordWrap(true);
    root->addWidget(m_previewStatus);

    m_previewView = new QTextBrowser(page);
    m_previewView->setObjectName(QStringLiteral("bibPreviewView"));
    m_previewView->setOpenExternalLinks(false);
    root->addWidget(m_previewView, 1);

    auto* buttons = new QHBoxLayout;
    auto* refreshButton = new QPushButton(QStringLiteral("重新生成"), page);
    refreshButton->setObjectName(QStringLiteral("bibPreviewRefresh"));
    connect(refreshButton, &QPushButton::clicked, this, &BibToolsDialog::refreshPreview);
    auto* copyButton = new QPushButton(QStringLiteral("复制列表"), page);
    copyButton->setObjectName(QStringLiteral("bibPreviewCopy"));
    connect(copyButton, &QPushButton::clicked, this, &BibToolsDialog::onCopyPreview);
    buttons->addWidget(refreshButton);
    buttons->addWidget(copyButton);
    buttons->addStretch(1);
    root->addLayout(buttons);
    return page;
}

void BibToolsDialog::setSourceText(const QString& text) {
    m_sourceText = text;
    if (m_previewView) refreshPreview();
}

void BibToolsDialog::refreshPreview() {
    if (!m_previewView || !m_library) return;
    using namespace PaperStudio::Bib;
    const CitationService::BibliographyPreview preview =
        CitationService::bibliographyPreview(m_sourceText, *m_library, m_styleId);
    m_previewMissing = preview.missingKeys;
    m_previewView->setPlainText(preview.text.isEmpty()
        ? QStringLiteral("（正文中没有可预览的引用，或引用格式未生成条目）")
        : preview.text);
    QString status = QStringLiteral("按正文引用顺序生成：%1 条").arg(preview.entryCount);
    if (preview.missingKeys.isEmpty()) {
        status += QStringLiteral("；无断链");
    } else {
        status += QStringLiteral("；断链 %1 个：%2")
                      .arg(preview.missingKeys.size())
                      .arg(preview.missingKeys.join(QStringLiteral(", ")));
    }
    m_previewStatus->setText(status);
}

QString BibToolsDialog::previewText() const {
    return m_previewView ? m_previewView->toPlainText() : QString();
}

QStringList BibToolsDialog::previewMissingKeys() const { return m_previewMissing; }

void BibToolsDialog::onCopyPreview() {
    QApplication::clipboard()->setText(previewText());
    m_previewStatus->setText(m_previewStatus->text() + QStringLiteral("（已复制到剪贴板）"));
}

} // namespace paper
