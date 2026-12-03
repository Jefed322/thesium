#pragma once

#include "TaskStore.h"

#include <QTabWidget>

class QPoint;

namespace paper {
namespace task {
class DocumentSession;
class SessionRegistry;
} // namespace task

/**
 * 多文档标签工作区：封装 QTabWidget，标签显示文件名 + 脏标记。
 * 右键菜单提供"在源码中显示 / 关联任务 / 关闭 / 关闭其它"。
 */
class WorkspaceWidget : public QTabWidget {
    Q_OBJECT

public:
    explicit WorkspaceWidget(task::SessionRegistry* registry, task::TaskStore* store,
                             QWidget* parent = nullptr);
    ~WorkspaceWidget() override;

    void addSession(task::DocumentSession* session);
    void removeSession(int docId);
    void setActive(int docId);
    void updateDirty(int docId, bool dirty);

    task::DocumentSession* sessionAt(int index) const;
    task::DocumentSession* currentSession() const;
    int currentDocumentId() const;

Q_SIGNALS:
    void documentActivated(QString docId);
    void showInSourceRequested(int docId);
    void documentCloseRequested(int docId);

private Q_SLOTS:
    void onCurrentChanged(int index);
    void onTabContextMenu(const QPoint& pos);
    void onTabCloseRequested(int index);

private:
    int indexOfDocument(int docId) const;
    void relabel(int index);
    void associateTask(task::DocumentSession* session);
    void closeDocument(int docId);
    void closeOtherDocuments(int docId);

    task::SessionRegistry* m_registry = nullptr;
    task::TaskStore* m_store = nullptr;
    bool m_updating = false;
};

} // namespace paper
