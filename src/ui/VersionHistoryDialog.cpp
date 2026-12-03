#include "VersionHistoryDialog.h"

#include "TextDiff.h"
#include "TextMerge.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace paper {

namespace {

/** 列表项里的分支 / 父版本摘要，例如 "feature · ←v123…"。 */
QString branchSummary(const VersionRecord& v) {
    QString s = v.branch.isEmpty() ? QStringLiteral("main") : v.branch;
    if (v.isMerge) s += QStringLiteral(" · 合并");
    if (!v.parents.isEmpty()) {
        QStringList ps;
        for (int i = 0; i < v.parents.size() && i < 2; ++i) {
            QString id = v.parents.at(i);
            if (id.size() > 12) id = id.left(12) + QStringLiteral("…");
            ps.append(id);
        }
        s += QStringLiteral(" · ←") + ps.join(QStringLiteral(", "));
    }
    if (v.isAnchor) s += QStringLiteral(" · 锚点");
    return s;
}

} // namespace

VersionHistoryDialog::VersionHistoryDialog(VersionStore* store, const QString& filePath,
                                           const QString& currentSource, QWidget* parent)
    : QDialog(parent), m_store(store), m_filePath(filePath), m_currentSource(currentSource) {
    setWindowTitle(QStringLiteral("版本历史"));
    resize(980, 620);

    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_diffView = new QTextBrowser(this);
    m_diffView->setReadOnly(true);
    m_diffView->setOpenExternalLinks(false);
    m_summary = new QLabel(this);
    m_summary->setTextInteractionFlags(Qt::TextBrowserInteraction);

    auto* left = new QVBoxLayout;
    left->addWidget(new QLabel(QStringLiteral("历史版本（最新在前）"), this));
    left->addWidget(m_list, 1);

    auto* right = new QVBoxLayout;
    right->addWidget(new QLabel(QStringLiteral("与当前文档的差异"), this));
    right->addWidget(m_diffView, 1);
    right->addWidget(m_summary);

    auto* body = new QHBoxLayout;
    body->addLayout(left, 1);
    body->addLayout(right, 2);

    m_branchButton = new QPushButton(QStringLiteral("从此版本创建分支…"), this);
    m_branchButton->setEnabled(false);
    m_mergeButton = new QPushButton(QStringLiteral("合并到当前…"), this);
    m_mergeButton->setEnabled(false);
    auto* treeButtons = new QHBoxLayout;
    treeButtons->addWidget(m_branchButton);
    treeButtons->addWidget(m_mergeButton);
    treeButtons->addStretch(1);

    m_restoreButton = new QPushButton(QStringLiteral("恢复选中版本"), this);
    m_restoreButton->setEnabled(false);
    m_deleteButton = new QPushButton(QStringLiteral("删除选中版本"), this);
    m_deleteButton->setEnabled(false);
    auto* closeButton = new QPushButton(QStringLiteral("关闭"), this);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(m_deleteButton);
    buttons->addWidget(m_restoreButton);
    buttons->addWidget(closeButton);

    auto* root = new QVBoxLayout(this);
    root->addLayout(body, 1);
    root->addLayout(treeButtons);
    root->addLayout(buttons);

    connect(m_list, &QListWidget::currentRowChanged, this, &VersionHistoryDialog::onSelectionChanged);
    connect(m_restoreButton, &QPushButton::clicked, this, &VersionHistoryDialog::onRestore);
    connect(m_deleteButton, &QPushButton::clicked, this, &VersionHistoryDialog::onDelete);
    connect(m_branchButton, &QPushButton::clicked, this, &VersionHistoryDialog::onBranchFromSelection);
    connect(m_mergeButton, &QPushButton::clicked, this, &VersionHistoryDialog::onMergeIntoCurrent);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);

    refreshList();
}

void VersionHistoryDialog::refreshList() {
    m_versions = m_store->list(m_filePath);
    m_list->clear();
    for (const VersionRecord& v : m_versions) {
        const QString when = QDateTime::fromMSecsSinceEpoch(v.timestampMs)
                                 .toString(QStringLiteral("MM-dd HH:mm:ss"));
        const QString label = v.label.isEmpty() ? QStringLiteral("（无说明）") : v.label;
        m_list->addItem(QStringLiteral("%1  %2  [%3]  %4 字")
                            .arg(when, label, branchSummary(v)).arg(v.sizeChars));
    }
    if (m_versions.isEmpty()) {
        m_list->addItem(QStringLiteral("（尚无版本，先用“文件 → 保存版本…”创建）"));
        m_list->item(0)->setFlags(Qt::NoItemFlags);
    }
    onSelectionChanged();
}

void VersionHistoryDialog::onSelectionChanged() {
    const int row = m_list->currentRow();
    const bool valid = row >= 0 && row < m_versions.size();
    m_restoreButton->setEnabled(valid);
    m_deleteButton->setEnabled(valid);
    m_branchButton->setEnabled(valid);
    m_mergeButton->setEnabled(valid);
    showDiff();
}

void VersionHistoryDialog::showDiff() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_versions.size()) {
        m_diffView->clear();
        m_summary->clear();
        return;
    }
    const VersionRecord rec = m_store->get(m_filePath, m_versions.at(row).id);
    const QVector<DiffLine> lines = TextDiff::diff(rec.source, m_currentSource);
    m_diffView->setHtml(TextDiff::toHtml(lines));
    const DiffStats s = TextDiff::stats(lines);
    m_summary->setText(QStringLiteral("选中版本 → 当前文档：新增 %1 行，删除 %2 行，未变 %3 行")
                           .arg(s.added).arg(s.removed).arg(s.context));
}

void VersionHistoryDialog::onRestore() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_versions.size()) return;
    const QString when = QDateTime::fromMSecsSinceEpoch(m_versions.at(row).timestampMs)
                             .toString(QStringLiteral("MM-dd HH:mm:ss"));
    const auto answer = QMessageBox::question(
        this, QStringLiteral("恢复版本"),
        QStringLiteral("将当前文档替换为 %1 的版本？\n当前内容可通过撤销恢复。").arg(when),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    m_restored = m_store->get(m_filePath, m_versions.at(row).id);
    if (m_restored.id.isEmpty()) return;
    accept();
}

void VersionHistoryDialog::onDelete() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_versions.size()) return;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("删除版本"), QStringLiteral("删除选中的版本？此操作不可撤销。"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;
    m_store->remove(m_filePath, m_versions.at(row).id);
    refreshList();
}

void VersionHistoryDialog::onBranchFromSelection() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_versions.size()) return;
    const VersionRecord selected = m_store->get(m_filePath, m_versions.at(row).id);
    if (selected.id.isEmpty()) return;

    bool ok = false;
    const QString branchName = QInputDialog::getText(
        this, QStringLiteral("从此版本创建分支"), QStringLiteral("新分支名称："),
        QLineEdit::Normal, QStringLiteral("feature"), &ok);
    if (!ok || branchName.trimmed().isEmpty()) return;
    const QString label = QInputDialog::getText(
        this, QStringLiteral("从此版本创建分支"), QStringLiteral("说明："),
        QLineEdit::Normal, QString(), &ok);
    if (!ok) return;

    // 新分支的首个版本内容取自选中版本，父版本即选中版本。
    const VersionRecord created = m_store->create(
        m_filePath, selected.source, label, 50,
        QStringList{selected.id}, branchName.trimmed());
    refreshList();
    if (!created.id.isEmpty()) {
        for (int i = 0; i < m_versions.size(); ++i) {
            if (m_versions.at(i).id == created.id) {
                m_list->setCurrentRow(i);
                break;
            }
        }
    }
}

VersionRecord VersionHistoryDialog::findCommonBase(const VersionRecord& selected) const {
    const QVector<VersionRecord> all = m_store->list(m_filePath);
    QHash<QString, VersionRecord> byId;
    for (const VersionRecord& v : all) byId.insert(v.id, v);

    // 选中版本的祖先集合（含自身）。
    QSet<QString> ancestors;
    QVector<QString> stack{selected.id};
    while (!stack.isEmpty()) {
        const QString id = stack.takeLast();
        if (ancestors.contains(id)) continue;
        ancestors.insert(id);
        const auto it = byId.constFind(id);
        if (it != byId.constEnd()) {
            for (const QString& p : it.value().parents) stack.append(p);
        }
    }

    // 当前文档视为 main 分支最新版本的后续工作；无 main 时退化为最新一条。
    QString currentHeadId;
    for (const VersionRecord& v : all) {
        if (v.branch.isEmpty() || v.branch == QStringLiteral("main")) {
            currentHeadId = v.id;
            break;
        }
    }
    if (currentHeadId.isEmpty() && !all.isEmpty()) currentHeadId = all.first().id;

    // 从当前 head 向上找第一个同时属于选中版本祖先的版本，即最近共同祖先。
    QSet<QString> visited;
    stack.clear();
    if (!currentHeadId.isEmpty()) stack.append(currentHeadId);
    while (!stack.isEmpty()) {
        const QString id = stack.takeLast();
        if (visited.contains(id)) continue;
        visited.insert(id);
        const auto it = byId.constFind(id);
        if (it == byId.constEnd()) continue;
        if (ancestors.contains(id)) {
            VersionRecord base = it.value();
            base.source = m_store->get(m_filePath, base.id).source;
            return base;
        }
        for (const QString& p : it.value().parents) stack.append(p);
    }

    // 没有共同祖先：退化为选中版本的第一个父版本。
    if (!selected.parents.isEmpty()) {
        const VersionRecord parent = m_store->get(m_filePath, selected.parents.first());
        if (!parent.id.isEmpty()) return parent;
    }
    return {};
}

void VersionHistoryDialog::onMergeIntoCurrent() {
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_versions.size()) return;
    const VersionRecord selected = m_store->get(m_filePath, m_versions.at(row).id);
    if (selected.id.isEmpty()) return;

    const VersionRecord base = findCommonBase(selected);
    const QString baseText = base.id.isEmpty() ? QString() : m_store->get(m_filePath, base.id).source;
    const MergeResult merged = TextMerge::mergeThreeWay(baseText, m_currentSource, selected.source);
    m_mergeConflictCount = merged.conflicts.size();

    const QString question = merged.hasConflict
        ? QStringLiteral("合并产生 %1 处冲突，结果中已插入冲突标记。\n是否仍接受该结果并应用到当前文档？")
              .arg(merged.conflicts.size())
        : QStringLiteral("合并完成，没有冲突。将结果应用到当前文档？");
    const auto answer = QMessageBox::question(
        this, QStringLiteral("合并到当前"), question,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    m_mergedResult = merged.text;
    m_hasMergeResult = true;
    accept();
}

} // namespace paper
