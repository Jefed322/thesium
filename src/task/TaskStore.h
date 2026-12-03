#pragma once

#include "WorkspaceState.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace paper {
namespace task {

struct ProjectRecord {
    int id = 0;
    QString name;
    QString rootPath;
    QString createdAt;
    QString updatedAt;
};

struct DocumentRecord {
    int id = 0;
    int projectId = 0;
    QString path;
    QString kind = QStringLiteral("tex"); // tex / docx
    QString title;
    QString createdAt;
    QString updatedAt;
};

struct TaskRecord {
    int id = 0;
    int projectId = 0;
    int parentId = 0;
    QString title;
    QString status = QStringLiteral("todo"); // todo / doing / review / done
    int progress = 0;                        // 0..100
    QString dueDate;                         // ISO yyyy-MM-dd, 空表示无期限
    int priority = 0;
    QString notes;
    QVector<int> documentIds;                // 通过 task_documents 关联
    QString createdAt;
    QString updatedAt;
};

/**
 * 任务与多文档工作区的 SQLite 持久化。
 * 使用 QSQLITE + WAL；数据库路径由构造参数传入；所有 SQL 均使用参数绑定。
 * 非 QObject，便于在单元测试中直接栈上构造。
 */
class TaskStore {
public:
    explicit TaskStore(QString dbPath = QString());
    ~TaskStore();

    TaskStore(const TaskStore&) = delete;
    TaskStore& operator=(const TaskStore&) = delete;

    bool open();
    void close();
    bool isOpen() const { return m_db.isOpen(); }
    QString databasePath() const { return m_dbPath; }
    QString errorString() const { return m_error; }
    int schemaVersion() const;

    // projects
    int createProject(const ProjectRecord& project);
    QVector<ProjectRecord> projects() const;

    // documents CRUD
    int createDocument(const DocumentRecord& document);
    bool updateDocument(const DocumentRecord& document);
    bool deleteDocument(int documentId);
    DocumentRecord document(int documentId) const;
    DocumentRecord findDocumentByPath(const QString& path) const;
    QVector<DocumentRecord> documents(int projectId = 0) const;

    // tasks CRUD
    int createTask(const TaskRecord& task);
    bool updateTask(const TaskRecord& task);
    bool deleteTask(int taskId);
    TaskRecord task(int taskId) const;
    QVector<TaskRecord> tasks(int projectId = 0) const;
    bool setStatus(int taskId, const QString& status);
    bool setProgress(int taskId, int progress);

    // task <-> document 多对多关系
    bool link(int taskId, int documentId,
              const QString& role = QStringLiteral("reference"));
    bool unlink(int taskId, int documentId);
    QString linkRole(int taskId, int documentId) const;
    QVector<DocumentRecord> documentsForTask(int taskId) const;
    QVector<int> taskIdsForDocument(int documentId) const;
    bool setTaskDocuments(int taskId, const QVector<int>& documentIds);

    // 工作区（open_tabs 表）
    bool saveWorkspace(const WorkspaceState& state);
    WorkspaceState loadWorkspace() const;

    // task_activity
    bool recordActivity(int taskId, const QString& action,
                        const QString& detail = QString());
    QStringList activityForTask(int taskId) const;

    static bool isValidStatus(const QString& status);
    static bool isValidRole(const QString& role);

private:
    bool ensureSchema();
    bool bindAndExec(QSqlQuery& query, const QString& sql,
                     const QVector<QVariant>& values) const;
    void setError(const QString& message) const;
    void loadDocumentIds(QVector<TaskRecord>& records) const;
    static QString nowUtc();

    QString m_dbPath;
    QString m_connectionName;
    mutable QString m_error;
    QSqlDatabase m_db;
};

} // namespace task
} // namespace paper
