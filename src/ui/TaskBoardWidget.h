#pragma once

#include "TaskStore.h"

#include <QWidget>

class QListWidget;
class QListWidgetItem;

namespace paper {

using task::DocumentRecord;
using task::TaskRecord;

/**
 * 四列任务看板：todo / doing / review / done。
 * 支持列间拖拽改状态；逾期任务显示为红色文字；双击卡片发出其关联文档路径。
 */
class TaskBoardWidget : public QWidget {
    Q_OBJECT

public:
    explicit TaskBoardWidget(QWidget* parent = nullptr);
    ~TaskBoardWidget() override;

    void setTasks(const QVector<TaskRecord>& tasks);
    void setDocuments(const QVector<DocumentRecord>& documents);
    QVector<TaskRecord> tasks() const { return m_tasks; }
    QVector<DocumentRecord> documents() const { return m_documents; }

Q_SIGNALS:
    void taskOpenDocuments(const QStringList& paths);
    void taskStatusChanged(int taskId, const QString& status);

private Q_SLOTS:
    void onItemDoubleClicked(QListWidgetItem* item);
    void onTaskDropped(int taskId, const QString& status);

private:
    void rebuild();
    QListWidget* columnFor(const QString& status) const;

    QVector<TaskRecord> m_tasks;
    QVector<DocumentRecord> m_documents;
    QVector<QListWidget*> m_columns;
};

} // namespace paper
