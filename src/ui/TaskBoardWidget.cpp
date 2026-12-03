#include "TaskBoardWidget.h"

#include <QBrush>
#include <QColor>
#include <QDate>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMimeData>

namespace paper {
namespace {

const char* const kTaskMimeType = "application/x-paper-task-id";

QStringList statusKeys() {
    return {QStringLiteral("todo"), QStringLiteral("doing"),
            QStringLiteral("review"), QStringLiteral("done")};
}

QStringList statusTitles() {
    return {QStringLiteral("To do"), QStringLiteral("Doing"),
            QStringLiteral("Review"), QStringLiteral("Done")};
}

} // namespace

/** 单列列表：只接受本模块自定义的任务 id mime，避免外部任意拖入。 */
class TaskColumnWidget : public QListWidget {
    Q_OBJECT

public:
    explicit TaskColumnWidget(const QString& status, QWidget* parent = nullptr)
        : QListWidget(parent), m_status(status) {
        setObjectName(QStringLiteral("taskColumn_") + status);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setMovement(QListView::Static);
    }

    QString status() const { return m_status; }

Q_SIGNALS:
    void taskDropped(int taskId, const QString& status);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData()->hasFormat(QString::fromLatin1(kTaskMimeType))) {
            event->acceptProposedAction();
        } else {
            QListWidget::dragEnterEvent(event);
        }
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (event->mimeData()->hasFormat(QString::fromLatin1(kTaskMimeType))) {
            event->acceptProposedAction();
        } else {
            QListWidget::dragMoveEvent(event);
        }
    }

    void dropEvent(QDropEvent* event) override {
        const QByteArray payload = event->mimeData()->data(QString::fromLatin1(kTaskMimeType));
        if (!payload.isEmpty()) {
            bool ok = false;
            const int taskId = payload.toInt(&ok);
            if (ok) {
                event->acceptProposedAction();
                Q_EMIT taskDropped(taskId, m_status);
                return;
            }
        }
        QListWidget::dropEvent(event);
    }

    void startDrag(Qt::DropActions) override {
        QListWidgetItem* item = currentItem();
        if (!item) return;
        auto* mimeData = new QMimeData;
        mimeData->setData(QString::fromLatin1(kTaskMimeType),
                          QByteArray::number(item->data(Qt::UserRole).toInt()));
        mimeData->setText(item->text());
        auto* drag = new QDrag(this);
        drag->setMimeData(mimeData);
        drag->exec(Qt::MoveAction);
    }

private:
    QString m_status;
};

TaskBoardWidget::TaskBoardWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QHBoxLayout(this);
    const QStringList keys = statusKeys();
    for (int i = 0; i < keys.size(); ++i) {
        auto* column = new TaskColumnWidget(keys.at(i), this);
        column->setObjectName(QStringLiteral("taskBoardColumn_") + keys.at(i));
        layout->addWidget(column);
        m_columns.append(column);
        connect(column, &TaskColumnWidget::taskDropped,
                this, &TaskBoardWidget::onTaskDropped);
        connect(column, &QListWidget::itemDoubleClicked,
                this, &TaskBoardWidget::onItemDoubleClicked);
    }
}

TaskBoardWidget::~TaskBoardWidget() = default;

void TaskBoardWidget::setTasks(const QVector<TaskRecord>& tasks) {
    m_tasks = tasks;
    rebuild();
}

void TaskBoardWidget::setDocuments(const QVector<DocumentRecord>& documents) {
    m_documents = documents;
    rebuild();
}

QListWidget* TaskBoardWidget::columnFor(const QString& status) const {
    for (QListWidget* column : m_columns) {
        auto* taskColumn = qobject_cast<TaskColumnWidget*>(column);
        if (taskColumn && taskColumn->status() == status) return column;
    }
    return m_columns.isEmpty() ? nullptr : m_columns.first();
}

void TaskBoardWidget::rebuild() {
    for (QListWidget* column : m_columns) column->clear();

    const QStringList titles = statusTitles();
    for (int i = 0; i < m_columns.size() && i < titles.size(); ++i) {
        m_columns.at(i)->setProperty("columnTitle", titles.at(i));
    }

    const QDate today = QDate::currentDate();
    for (const TaskRecord& task : m_tasks) {
        QListWidget* column = columnFor(task.status);
        if (!column) continue;

        auto* item = new QListWidgetItem(task.title);
        item->setData(Qt::UserRole, task.id);
        item->setData(Qt::UserRole + 1, task.status);
        QString tooltip = QStringLiteral("%1\nstatus: %2\nprogress: %3%")
                              .arg(task.title, task.status)
                              .arg(task.progress);
        if (!task.dueDate.isEmpty()) tooltip += QStringLiteral("\ndue: ") + task.dueDate;
        item->setToolTip(tooltip);

        const QDate due = QDate::fromString(task.dueDate, Qt::ISODate);
        const bool overdue = !task.dueDate.isEmpty() && due.isValid() &&
                             due < today && task.status != QStringLiteral("done");
        if (overdue) item->setForeground(QBrush(QColor(QStringLiteral("#c62828"))));

        column->addItem(item);
    }
}

void TaskBoardWidget::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    const int taskId = item->data(Qt::UserRole).toInt();
    for (const TaskRecord& task : m_tasks) {
        if (task.id != taskId) continue;
        QStringList paths;
        for (const DocumentRecord& document : m_documents) {
            if (task.documentIds.contains(document.id) && !document.path.isEmpty()) {
                paths.append(document.path);
            }
        }
        Q_EMIT taskOpenDocuments(paths);
        return;
    }
}

void TaskBoardWidget::onTaskDropped(int taskId, const QString& status) {
    for (TaskRecord& task : m_tasks) {
        if (task.id == taskId) {
            task.status = status;
            break;
        }
    }
    rebuild();
    Q_EMIT taskStatusChanged(taskId, status);
}

} // namespace paper

#include "TaskBoardWidget.moc"
