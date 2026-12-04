#pragma once

#include <QTreeWidget>
#include <QStringList>
#include <QContextMenuEvent>

#include "LibraryGroups.h"

class QDropEvent;
class QDragEnterEvent;

namespace paper {

/**
 * 文献分组树：虚拟节点（全部文献 / 未分组 / 回收站）+ 两级用户分组。
 * 支持从文献列表拖拽条目到分组节点。
 */
class BibGroupTree : public QTreeWidget {
    Q_OBJECT
public:
    explicit BibGroupTree(QWidget* parent = nullptr);

    void setGroups(const PaperStudio::Bib::LibraryGroups& groups);
    PaperStudio::Bib::LibraryGroups groups() const;

    QString currentGroupId() const;
    void selectAll();

Q_SIGNALS:
    /** 选中分组变化；groupId 为空表示"全部文献"。 */
    void groupSelected(const QString& groupId);
    /** 条目被拖拽到分组；groupId 为空表示移到未分组。 */
    void entriesDropped(const QStringList& keys, const QString& groupId);
    void groupsChanged();
    void createGroupRequested();
    void renameGroupRequested(const QString& id);
    void deleteGroupRequested(const QString& id);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private Q_SLOTS:
    void onCurrentItemChanged(QTreeWidgetItem* current, QTreeWidgetItem* previous);

private:
    void rebuild();
    PaperStudio::Bib::LibraryGroups m_groups;
};

} // namespace paper
