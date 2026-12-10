#include "BibGroupTree.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QInputDialog>
#include <QMenu>
#include <QMimeData>

namespace paper {

namespace {
constexpr int kRoleGroupId = Qt::UserRole + 1;
constexpr int kRoleVirtual = Qt::UserRole + 2;
constexpr int kRoleSmart = Qt::UserRole + 3;
const QString kAllGroups = QStringLiteral("__all__");
const QString kUngrouped = QStringLiteral("__ungrouped__");
const QString kTrash = QStringLiteral("__trash__");
} // namespace

BibGroupTree::BibGroupTree(QWidget* parent) : QTreeWidget(parent) {
    setObjectName(QStringLiteral("bibGroupTree"));
    setHeaderHidden(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setDragDropMode(QAbstractItemView::DropOnly);
    setAcceptDrops(true);
    setRootIsDecorated(true);
    setMinimumWidth(150);

    connect(this, &QTreeWidget::currentItemChanged,
            this, &BibGroupTree::onCurrentItemChanged);
    rebuild();
}

void BibGroupTree::setGroups(const PaperStudio::Bib::LibraryGroups& groups) {
    m_groups = groups;
    rebuild();
}

PaperStudio::Bib::LibraryGroups BibGroupTree::groups() const { return m_groups; }

void BibGroupTree::setSmartGroups(const PaperStudio::Bib::SmartGroupSet& groups) {
    m_smartGroups = groups;
    rebuild();
}

void BibGroupTree::rebuild() {
    const QString selected = currentGroupId();
    clear();

    auto* all = new QTreeWidgetItem(this);
    all->setText(0, QStringLiteral("全部文献"));
    all->setData(0, kRoleGroupId, kAllGroups);
    all->setData(0, kRoleVirtual, true);

    auto* ungrouped = new QTreeWidgetItem(this);
    ungrouped->setText(0, QStringLiteral("未分组"));
    ungrouped->setData(0, kRoleGroupId, kUngrouped);
    ungrouped->setData(0, kRoleVirtual, true);

    auto* trash = new QTreeWidgetItem(this);
    trash->setText(0, QStringLiteral("回收站"));
    trash->setData(0, kRoleGroupId, kTrash);
    trash->setData(0, kRoleVirtual, true);

    auto* userRoot = new QTreeWidgetItem(this);
    userRoot->setText(0, QStringLiteral("我的分组"));
    userRoot->setData(0, kRoleVirtual, true);
    userRoot->setFlags(userRoot->flags() & ~Qt::ItemIsDropEnabled);

    const auto nodes = m_groups.nodes();
    for (const auto& node : nodes) {
        QTreeWidgetItem* parentItem = userRoot;
        if (!node.parentId.isEmpty()) {
            for (int i = 0; i < userRoot->childCount(); ++i) {
                if (userRoot->child(i)->data(0, kRoleGroupId).toString() == node.parentId) {
                    parentItem = userRoot->child(i);
                    break;
                }
            }
        }
        auto* item = new QTreeWidgetItem(parentItem);
        item->setText(0, node.name);
        item->setData(0, kRoleGroupId, node.id);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }

    if (!m_smartGroups.groups().isEmpty()) {
        auto* smartRoot = new QTreeWidgetItem(this);
        smartRoot->setText(0, QStringLiteral("智能分组"));
        smartRoot->setData(0, kRoleVirtual, true);
        smartRoot->setData(0, kRoleGroupId, QStringLiteral("__smart_root__"));
        smartRoot->setFlags(smartRoot->flags() & ~Qt::ItemIsDropEnabled);
        for (const auto& group : m_smartGroups.groups()) {
            auto* smartItem = new QTreeWidgetItem(smartRoot);
            smartItem->setText(0, group.name);
            smartItem->setData(0, kRoleGroupId, group.id);
            smartItem->setData(0, kRoleSmart, true);
            smartItem->setToolTip(0, group.describe());
            smartItem->setFlags(smartItem->flags() & ~Qt::ItemIsDropEnabled);
        }
    }
    expandAll();

    // 恢复选择
    for (int i = 0; i < topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = topLevelItem(i);
        if (item->data(0, kRoleGroupId).toString() == selected) {
            setCurrentItem(item);
            return;
        }
        for (int j = 0; j < item->childCount(); ++j) {
            if (item->child(j)->data(0, kRoleGroupId).toString() == selected) {
                setCurrentItem(item->child(j));
                return;
            }
        }
    }
    setCurrentItem(all);
}

QString BibGroupTree::currentGroupId() const {
    QTreeWidgetItem* item = currentItem();
    if (!item) return kAllGroups;
    const QString id = item->data(0, kRoleGroupId).toString();
    return id.isEmpty() ? kAllGroups : id;
}

void BibGroupTree::selectAll() {
    for (int i = 0; i < topLevelItemCount(); ++i) {
        if (topLevelItem(i)->data(0, kRoleGroupId).toString() == kAllGroups) {
            setCurrentItem(topLevelItem(i));
            return;
        }
    }
}

void BibGroupTree::onCurrentItemChanged(QTreeWidgetItem* current, QTreeWidgetItem*) {
    if (!current) return;
    if (current->data(0, kRoleSmart).toBool()) {
        Q_EMIT smartGroupSelected(current->data(0, kRoleGroupId).toString());
        return;
    }
    if (current->data(0, kRoleVirtual).toBool()
        && current->data(0, kRoleGroupId).toString() == QStringLiteral("__smart_root__")) {
        return;
    }
    Q_EMIT groupSelected(currentGroupId());
}

void BibGroupTree::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat(QStringLiteral("application/x-thesium-bib-keys"))
        || event->mimeData()->hasText()) {
        event->acceptProposedAction();
    } else {
        QTreeWidget::dragEnterEvent(event);
    }
}

void BibGroupTree::dropEvent(QDropEvent* event) {
    const QMimeData* mime = event->mimeData();
    const bool custom = mime->hasFormat(QStringLiteral("application/x-thesium-bib-keys"));
    if (!custom && !mime->hasText()) {
        QTreeWidget::dropEvent(event);
        return;
    }
    const QTreeWidgetItem* item = itemAt(event->position().toPoint());
    if (!item) return;
    if (item->data(0, kRoleSmart).toBool()) return;   // 智能分组成员按规则计算，不接受拖入
    const QString id = item->data(0, kRoleGroupId).toString();

    QStringList keys;
    if (custom) {
        keys = QString::fromUtf8(
            mime->data(QStringLiteral("application/x-thesium-bib-keys")))
            .split(',', Qt::SkipEmptyParts);
    } else {
        // 从列表项文本 "[本地 key] ..." 解析 key
        const QStringList lines = mime->text().split('\n', Qt::SkipEmptyParts);
        for (const QString& line : lines) {
            const int start = line.indexOf(QStringLiteral("[本地 "));
            if (start < 0) continue;
            const int end = line.indexOf(QStringLiteral("]"), start);
            if (end > start) keys << line.mid(start + 4, end - start - 4).trimmed();
        }
    }
    if (keys.isEmpty()) return;
    QString groupId = id;
    if (id == kAllGroups) groupId = QString();       // 全部 = 清除分组
    else if (id == kUngrouped) groupId = QString();
    else if (id == kTrash) groupId = QString();      // 回收站由主面板处理
    else if (item->data(0, kRoleVirtual).toBool()) return;
    Q_EMIT entriesDropped(keys, groupId);
    event->acceptProposedAction();
}

void BibGroupTree::contextMenuEvent(QContextMenuEvent* event) {
    QTreeWidgetItem* item = itemAt(event->pos());
    if (item && item->data(0, kRoleSmart).toBool()) {
        QMenu menu(this);
        QAction* manageAction = menu.addAction(QStringLiteral("管理智能分组"));
        connect(manageAction, &QAction::triggered,
                this, &BibGroupTree::manageSmartGroupsRequested);
        menu.exec(event->globalPos());
        return;
    }
    QMenu menu(this);
    QAction* createAction = menu.addAction(QStringLiteral("新建分组"));
    connect(createAction, &QAction::triggered, this, &BibGroupTree::createGroupRequested);
    if (item && !item->data(0, kRoleVirtual).toBool()) {
        const QString id = item->data(0, kRoleGroupId).toString();
        QAction* renameAction = menu.addAction(QStringLiteral("重命名"));
        QAction* deleteAction = menu.addAction(QStringLiteral("删除分组"));
        connect(renameAction, &QAction::triggered, this, [this, id]() {
            Q_EMIT renameGroupRequested(id);
        });
        connect(deleteAction, &QAction::triggered, this, [this, id]() {
            Q_EMIT deleteGroupRequested(id);
        });
    }
    menu.exec(event->globalPos());
}

} // namespace paper
