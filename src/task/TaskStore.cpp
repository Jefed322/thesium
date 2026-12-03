#include "TaskStore.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>

#include <atomic>
#include <utility>

namespace paper {
namespace task {

namespace {

constexpr int kSchemaVersion = 1;

std::atomic<int>& connectionCounter() {
    static std::atomic<int> counter{0};
    return counter;
}

QString columnText(const QSqlQuery& query, int column) {
    return query.value(column).toString();
}

DocumentRecord documentFromQuery(const QSqlQuery& query) {
    DocumentRecord record;
    record.id = query.value(0).toInt();
    record.projectId = query.value(1).toInt();
    record.path = query.value(2).toString();
    record.kind = query.value(3).toString();
    record.title = query.value(4).toString();
    record.createdAt = query.value(5).toString();
    record.updatedAt = query.value(6).toString();
    return record;
}

TaskRecord taskFromQuery(const QSqlQuery& query) {
    TaskRecord record;
    record.id = query.value(0).toInt();
    record.projectId = query.value(1).toInt();
    record.parentId = query.value(2).toInt();
    record.title = query.value(3).toString();
    record.status = query.value(4).toString();
    record.progress = query.value(5).toInt();
    record.dueDate = query.value(6).toString();
    record.priority = query.value(7).toInt();
    record.notes = query.value(8).toString();
    record.createdAt = query.value(9).toString();
    record.updatedAt = query.value(10).toString();
    return record;
}

ProjectRecord projectFromQuery(const QSqlQuery& query) {
    ProjectRecord record;
    record.id = query.value(0).toInt();
    record.name = query.value(1).toString();
    record.rootPath = query.value(2).toString();
    record.createdAt = query.value(3).toString();
    record.updatedAt = query.value(4).toString();
    return record;
}

const char* const kDocumentColumns =
    "id, project_id, path, kind, title, created_at, updated_at";
const char* const kTaskColumns =
    "id, project_id, parent_id, title, status, progress, due_date, "
    "priority, notes, created_at, updated_at";

} // namespace

TaskStore::TaskStore(QString dbPath)
    : m_dbPath(std::move(dbPath)),
      m_connectionName(QStringLiteral("paper_task_%1")
                           .arg(connectionCounter().fetch_add(1) + 1)) {}

TaskStore::~TaskStore() {
    close();
    if (QSqlDatabase::contains(m_connectionName)) {
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

void TaskStore::setError(const QString& message) const {
    m_error = message;
}

QString TaskStore::nowUtc() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

bool TaskStore::isValidStatus(const QString& status) {
    return status == QStringLiteral("todo") || status == QStringLiteral("doing") ||
           status == QStringLiteral("review") || status == QStringLiteral("done");
}

bool TaskStore::isValidRole(const QString& role) {
    return role == QStringLiteral("primary") || role == QStringLiteral("reference");
}

bool TaskStore::open() {
    m_error.clear();
    if (m_db.isOpen()) return true;
    if (m_dbPath.isEmpty()) {
        setError(QStringLiteral("database path is empty"));
        return false;
    }

    const QFileInfo fileInfo(m_dbPath);
    const QString parentDir = fileInfo.absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        setError(QStringLiteral("cannot create directory: ") + parentDir);
        return false;
    }

    if (QSqlDatabase::contains(m_connectionName)) {
        m_db = QSqlDatabase::database(m_connectionName, false);
    } else {
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    }
    m_db.setDatabaseName(m_dbPath);
    if (!m_db.open()) {
        setError(m_db.lastError().text());
        return false;
    }

    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    pragma.exec(QStringLiteral("PRAGMA foreign_keys=ON"));

    if (!ensureSchema()) {
        close();
        return false;
    }
    return true;
}

void TaskStore::close() {
    if (m_db.isValid() && m_db.isOpen()) m_db.close();
}

bool TaskStore::ensureSchema() {
    const QStringList ddl = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS meta ("
                       "key TEXT PRIMARY KEY, value TEXT NOT NULL)"),
        QStringLiteral("INSERT OR IGNORE INTO meta(key, value) "
                       "VALUES('schema_version', '0')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS projects ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "name TEXT NOT NULL, "
                       "root_path TEXT NOT NULL DEFAULT '', "
                       "created_at TEXT NOT NULL DEFAULT '', "
                       "updated_at TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS documents ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "project_id INTEGER NOT NULL DEFAULT 0, "
                       "path TEXT NOT NULL, "
                       "kind TEXT NOT NULL DEFAULT 'tex' "
                       "CHECK(kind IN ('tex', 'docx')), "
                       "title TEXT NOT NULL DEFAULT '', "
                       "created_at TEXT NOT NULL DEFAULT '', "
                       "updated_at TEXT NOT NULL DEFAULT '', "
                       "UNIQUE(project_id, path))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS tasks ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "project_id INTEGER NOT NULL DEFAULT 0, "
                       "parent_id INTEGER NOT NULL DEFAULT 0, "
                       "title TEXT NOT NULL, "
                       "status TEXT NOT NULL DEFAULT 'todo' "
                       "CHECK(status IN ('todo', 'doing', 'review', 'done')), "
                       "progress INTEGER NOT NULL DEFAULT 0 "
                       "CHECK(progress >= 0 AND progress <= 100), "
                       "due_date TEXT NOT NULL DEFAULT '', "
                       "priority INTEGER NOT NULL DEFAULT 0, "
                       "notes TEXT NOT NULL DEFAULT '', "
                       "created_at TEXT NOT NULL DEFAULT '', "
                       "updated_at TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS task_documents ("
                       "task_id INTEGER NOT NULL, "
                       "document_id INTEGER NOT NULL, "
                       "role TEXT NOT NULL DEFAULT 'reference', "
                       "PRIMARY KEY(task_id, document_id), "
                       "FOREIGN KEY(task_id) REFERENCES tasks(id) ON DELETE CASCADE, "
                       "FOREIGN KEY(document_id) REFERENCES documents(id) ON DELETE CASCADE)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS open_tabs ("
                       "document_id INTEGER PRIMARY KEY, "
                       "is_active INTEGER NOT NULL DEFAULT 0, "
                       "mode TEXT NOT NULL DEFAULT 'source', "
                       "source_cursor INTEGER NOT NULL DEFAULT 0, "
                       "view_cursor INTEGER NOT NULL DEFAULT 0, "
                       "last_open_at INTEGER NOT NULL DEFAULT 0, "
                       "FOREIGN KEY(document_id) REFERENCES documents(id) ON DELETE CASCADE)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS task_activity ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "task_id INTEGER NOT NULL DEFAULT 0, "
                       "action TEXT NOT NULL, "
                       "detail TEXT NOT NULL DEFAULT '', "
                       "timestamp_ms INTEGER NOT NULL DEFAULT 0)")
    };

    QSqlQuery query(m_db);
    for (const QString& sql : ddl) {
        if (!query.exec(sql)) {
            setError(QStringLiteral("schema error: ") + query.lastError().text());
            return false;
        }
    }

    int version = 0;
    if (!query.exec(QStringLiteral("SELECT value FROM meta WHERE key = 'schema_version'")) ||
        !query.next()) {
        setError(QStringLiteral("cannot read schema_version: ") + query.lastError().text());
        return false;
    }
    version = query.value(0).toInt();

    if (version > kSchemaVersion) {
        setError(QStringLiteral("unsupported schema version: ") + QString::number(version));
        return false;
    }

    // v1 为基线版本；此处预留后续升级步骤，重复打开不会产生副作用。
    if (version < kSchemaVersion) {
        QSqlQuery update(m_db);
        if (!bindAndExec(update,
                         QStringLiteral("UPDATE meta SET value = ? WHERE key = 'schema_version'"),
                         {QString::number(kSchemaVersion)})) {
            return false;
        }
    }
    return true;
}

int TaskStore::schemaVersion() const {
    if (!m_db.isOpen()) return 0;
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT value FROM meta WHERE key = 'schema_version'")) ||
        !query.next()) {
        setError(QStringLiteral("cannot read schema_version: ") + query.lastError().text());
        return 0;
    }
    return query.value(0).toInt();
}

bool TaskStore::bindAndExec(QSqlQuery& query, const QString& sql,
                            const QVector<QVariant>& values) const {
    if (!m_db.isOpen()) {
        setError(QStringLiteral("database is not open"));
        return false;
    }
    if (!query.prepare(sql)) {
        setError(QStringLiteral("prepare failed: ") + query.lastError().text());
        return false;
    }
    for (QVariant value : values) {
        // QString 的默认构造是 null；绑定到 NOT NULL 列会失败。
        // 统一把 null 字符串规范为空串，保留其它类型的 null 语义。
        // QVariant::isNull() 只表示无效 variant；字符串本身为 null 需看 toString().isNull()。
        if (value.metaType().id() == QMetaType::QString && value.toString().isNull()) {
            value = QVariant(QStringLiteral(""));
        }
        query.addBindValue(value);
    }
    if (!query.exec()) {
        setError(QStringLiteral("exec failed: ") + query.lastError().text());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- projects

int TaskStore::createProject(const ProjectRecord& project) {
    const QString now = project.createdAt.isEmpty() ? nowUtc() : project.createdAt;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("INSERT INTO projects(name, root_path, created_at, updated_at) "
                                    "VALUES(?, ?, ?, ?)"),
                     {project.name, project.rootPath, now, now})) {
        return 0;
    }
    return query.lastInsertId().toInt();
}

QVector<ProjectRecord> TaskStore::projects() const {
    QVector<ProjectRecord> result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT id, name, root_path, created_at, updated_at "
                                    "FROM projects ORDER BY id"),
                     {})) {
        return result;
    }
    while (query.next()) result.append(projectFromQuery(query));
    return result;
}

// ---------------------------------------------------------------- documents

int TaskStore::createDocument(const DocumentRecord& document) {
    const QString now = document.createdAt.isEmpty() ? nowUtc() : document.createdAt;
    const QString kind = document.kind.isEmpty() ? QStringLiteral("tex") : document.kind;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("INSERT INTO documents"
                                    "(project_id, path, kind, title, created_at, updated_at) "
                                    "VALUES(?, ?, ?, ?, ?, ?)"),
                     {document.projectId, document.path, kind, document.title, now, now})) {
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool TaskStore::updateDocument(const DocumentRecord& document) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("UPDATE documents SET project_id = ?, path = ?, kind = ?, "
                                      "title = ?, updated_at = ? WHERE id = ?"),
                       {document.projectId, document.path,
                        document.kind.isEmpty() ? QStringLiteral("tex") : document.kind,
                        document.title, nowUtc(), document.id}) &&
           query.numRowsAffected() > 0;
}

bool TaskStore::deleteDocument(int documentId) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("DELETE FROM documents WHERE id = ?"),
                       {documentId}) &&
           query.numRowsAffected() > 0;
}

DocumentRecord TaskStore::document(int documentId) const {
    DocumentRecord result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT ") + QString::fromLatin1(kDocumentColumns) +
                         QStringLiteral(" FROM documents WHERE id = ?"),
                     {documentId})) {
        return result;
    }
    if (query.next()) result = documentFromQuery(query);
    return result;
}

DocumentRecord TaskStore::findDocumentByPath(const QString& path) const {
    DocumentRecord result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT ") + QString::fromLatin1(kDocumentColumns) +
                         QStringLiteral(" FROM documents WHERE path = ? LIMIT 1"),
                     {path})) {
        return result;
    }
    if (query.next()) result = documentFromQuery(query);
    return result;
}

QVector<DocumentRecord> TaskStore::documents(int projectId) const {
    QVector<DocumentRecord> result;
    QSqlQuery query(m_db);
    if (projectId > 0) {
        if (!bindAndExec(query,
                         QStringLiteral("SELECT ") + QString::fromLatin1(kDocumentColumns) +
                             QStringLiteral(" FROM documents WHERE project_id = ? ORDER BY id"),
                         {projectId})) {
            return result;
        }
    } else if (!bindAndExec(query,
                            QStringLiteral("SELECT ") + QString::fromLatin1(kDocumentColumns) +
                                QStringLiteral(" FROM documents ORDER BY id"),
                            {})) {
        return result;
    }
    while (query.next()) result.append(documentFromQuery(query));
    return result;
}

// ---------------------------------------------------------------- tasks

int TaskStore::createTask(const TaskRecord& task) {
    const QString now = task.createdAt.isEmpty() ? nowUtc() : task.createdAt;
    const QString status = isValidStatus(task.status) ? task.status : QStringLiteral("todo");
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("INSERT INTO tasks"
                                    "(project_id, parent_id, title, status, progress, due_date, "
                                    "priority, notes, created_at, updated_at) "
                                    "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"),
                     {task.projectId, task.parentId, task.title, status,
                      qBound(0, task.progress, 100), task.dueDate, task.priority,
                      task.notes, now, now})) {
        return 0;
    }
    const int id = query.lastInsertId().toInt();
    if (!task.documentIds.isEmpty()) setTaskDocuments(id, task.documentIds);
    return id;
}

bool TaskStore::updateTask(const TaskRecord& task) {
    const QString status = isValidStatus(task.status) ? task.status : QStringLiteral("todo");
    QSqlQuery query(m_db);
    const bool ok = bindAndExec(
        query,
        QStringLiteral("UPDATE tasks SET project_id = ?, parent_id = ?, title = ?, "
                       "status = ?, progress = ?, due_date = ?, priority = ?, notes = ?, "
                       "updated_at = ? WHERE id = ?"),
        {task.projectId, task.parentId, task.title, status,
         qBound(0, task.progress, 100), task.dueDate, task.priority, task.notes,
         nowUtc(), task.id});
    if (!ok) return false;
    if (!task.documentIds.isEmpty()) return setTaskDocuments(task.id, task.documentIds);
    return true;
}

bool TaskStore::deleteTask(int taskId) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("DELETE FROM tasks WHERE id = ?"),
                       {taskId}) &&
           query.numRowsAffected() > 0;
}

TaskRecord TaskStore::task(int taskId) const {
    TaskRecord result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT ") + QString::fromLatin1(kTaskColumns) +
                         QStringLiteral(" FROM tasks WHERE id = ?"),
                     {taskId})) {
        return result;
    }
    if (query.next()) {
        result = taskFromQuery(query);
        QVector<TaskRecord> one{result};
        loadDocumentIds(one);
        result = one.first();
    }
    return result;
}

QVector<TaskRecord> TaskStore::tasks(int projectId) const {
    QVector<TaskRecord> result;
    QSqlQuery query(m_db);
    if (projectId > 0) {
        if (!bindAndExec(query,
                         QStringLiteral("SELECT ") + QString::fromLatin1(kTaskColumns) +
                             QStringLiteral(" FROM tasks WHERE project_id = ? ORDER BY id"),
                         {projectId})) {
            return result;
        }
    } else if (!bindAndExec(query,
                            QStringLiteral("SELECT ") + QString::fromLatin1(kTaskColumns) +
                                QStringLiteral(" FROM tasks ORDER BY id"),
                            {})) {
        return result;
    }
    while (query.next()) result.append(taskFromQuery(query));
    loadDocumentIds(result);
    return result;
}

bool TaskStore::setStatus(int taskId, const QString& status) {
    if (!isValidStatus(status)) {
        setError(QStringLiteral("invalid status: ") + status);
        return false;
    }
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("UPDATE tasks SET status = ?, updated_at = ? WHERE id = ?"),
                       {status, nowUtc(), taskId}) &&
           query.numRowsAffected() > 0;
}

bool TaskStore::setProgress(int taskId, int progress) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("UPDATE tasks SET progress = ?, updated_at = ? WHERE id = ?"),
                       {qBound(0, progress, 100), nowUtc(), taskId}) &&
           query.numRowsAffected() > 0;
}

void TaskStore::loadDocumentIds(QVector<TaskRecord>& records) const {
    if (records.isEmpty()) return;
    QHash<int, QVector<int>> byTask;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT task_id, document_id FROM task_documents "
                                    "ORDER BY CASE WHEN role = 'primary' THEN 0 ELSE 1 END, "
                                    "document_id"),
                     {})) {
        return;
    }
    while (query.next()) {
        byTask[query.value(0).toInt()].append(query.value(1).toInt());
    }
    for (TaskRecord& record : records) record.documentIds = byTask.value(record.id);
}

// ---------------------------------------------------------------- relations

bool TaskStore::link(int taskId, int documentId, const QString& role) {
    const QString actualRole = isValidRole(role) ? role : QStringLiteral("reference");
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("INSERT OR REPLACE INTO task_documents"
                                      "(task_id, document_id, role) VALUES(?, ?, ?)"),
                       {taskId, documentId, actualRole});
}

bool TaskStore::unlink(int taskId, int documentId) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("DELETE FROM task_documents "
                                      "WHERE task_id = ? AND document_id = ?"),
                       {taskId, documentId}) &&
           query.numRowsAffected() > 0;
}

QString TaskStore::linkRole(int taskId, int documentId) const {
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT role FROM task_documents "
                                    "WHERE task_id = ? AND document_id = ?"),
                     {taskId, documentId})) {
        return QString();
    }
    return query.next() ? columnText(query, 0) : QString();
}

QVector<DocumentRecord> TaskStore::documentsForTask(int taskId) const {
    QVector<DocumentRecord> result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT d.id, d.project_id, d.path, d.kind, d.title, "
                                    "d.created_at, d.updated_at "
                                    "FROM documents d "
                                    "JOIN task_documents td ON td.document_id = d.id "
                                    "WHERE td.task_id = ? "
                                    "ORDER BY CASE WHEN td.role = 'primary' THEN 0 ELSE 1 END, "
                                    "d.id"),
                     {taskId})) {
        return result;
    }
    while (query.next()) result.append(documentFromQuery(query));
    return result;
}

QVector<int> TaskStore::taskIdsForDocument(int documentId) const {
    QVector<int> result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT task_id FROM task_documents "
                                    "WHERE document_id = ? ORDER BY task_id"),
                     {documentId})) {
        return result;
    }
    while (query.next()) result.append(query.value(0).toInt());
    return result;
}

bool TaskStore::setTaskDocuments(int taskId, const QVector<int>& documentIds) {
    if (!m_db.isOpen()) {
        setError(QStringLiteral("database is not open"));
        return false;
    }
    if (!m_db.transaction()) {
        setError(QStringLiteral("cannot start transaction: ") + m_db.lastError().text());
        return false;
    }
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("DELETE FROM task_documents WHERE task_id = ?"),
                     {taskId})) {
        m_db.rollback();
        return false;
    }
    for (int documentId : documentIds) {
        if (!link(taskId, documentId)) {
            m_db.rollback();
            return false;
        }
    }
    if (!m_db.commit()) {
        setError(QStringLiteral("cannot commit transaction: ") + m_db.lastError().text());
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- workspace

bool TaskStore::saveWorkspace(const WorkspaceState& state) {
    if (!m_db.isOpen()) {
        setError(QStringLiteral("database is not open"));
        return false;
    }
    if (!m_db.transaction()) {
        setError(QStringLiteral("cannot start transaction: ") + m_db.lastError().text());
        return false;
    }
    QSqlQuery query(m_db);
    if (!bindAndExec(query, QStringLiteral("DELETE FROM open_tabs"), {})) {
        m_db.rollback();
        return false;
    }
    for (int documentId : state.openDocumentIds) {
        const DocumentTabState tab = state.tabState(documentId);
        const QString mode = tab.mode.isEmpty() ? QStringLiteral("source") : tab.mode;
        if (!bindAndExec(query,
                         QStringLiteral("INSERT INTO open_tabs"
                                        "(document_id, is_active, mode, source_cursor, "
                                        "view_cursor, last_open_at) VALUES(?, ?, ?, ?, ?, ?)"),
                         {documentId, documentId == state.activeDocumentId ? 1 : 0,
                          mode, tab.sourceCursor, tab.viewCursor, tab.lastOpenAt})) {
            m_db.rollback();
            return false;
        }
    }
    if (!bindAndExec(query,
                     QStringLiteral("INSERT OR REPLACE INTO meta(key, value) "
                                    "VALUES('workspace_last_open_at', ?)"),
                     {QString::number(state.lastOpenAt)})) {
        m_db.rollback();
        return false;
    }
    if (!m_db.commit()) {
        setError(QStringLiteral("cannot commit transaction: ") + m_db.lastError().text());
        return false;
    }
    return true;
}

WorkspaceState TaskStore::loadWorkspace() const {
    WorkspaceState state;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT document_id, is_active, mode, source_cursor, "
                                    "view_cursor, last_open_at "
                                    "FROM open_tabs ORDER BY last_open_at, document_id"),
                     {})) {
        return state;
    }
    while (query.next()) {
        const int documentId = query.value(0).toInt();
        state.openDocumentIds.append(documentId);
        if (query.value(1).toInt() != 0) state.activeDocumentId = documentId;
        DocumentTabState tab;
        tab.mode = query.value(2).toString();
        tab.sourceCursor = query.value(3).toInt();
        tab.viewCursor = query.value(4).toInt();
        tab.lastOpenAt = query.value(5).toLongLong();
        state.tabs.insert(documentId, tab);
    }

    QSqlQuery metaQuery(m_db);
    if (bindAndExec(metaQuery,
                    QStringLiteral("SELECT value FROM meta "
                                   "WHERE key = 'workspace_last_open_at'"),
                    {}) &&
        metaQuery.next()) {
        state.lastOpenAt = metaQuery.value(0).toString().toLongLong();
    }
    return state;
}

// ---------------------------------------------------------------- activity

bool TaskStore::recordActivity(int taskId, const QString& action, const QString& detail) {
    QSqlQuery query(m_db);
    return bindAndExec(query,
                       QStringLiteral("INSERT INTO task_activity"
                                      "(task_id, action, detail, timestamp_ms) "
                                      "VALUES(?, ?, ?, ?)"),
                       {taskId, action, detail,
                        QDateTime::currentMSecsSinceEpoch()});
}

QStringList TaskStore::activityForTask(int taskId) const {
    QStringList result;
    QSqlQuery query(m_db);
    if (!bindAndExec(query,
                     QStringLiteral("SELECT action, detail FROM task_activity "
                                    "WHERE task_id = ? ORDER BY id"),
                     {taskId})) {
        return result;
    }
    while (query.next()) {
        const QString detail = query.value(1).toString();
        result.append(detail.isEmpty() ? columnText(query, 0)
                                       : columnText(query, 0) + QStringLiteral(": ") + detail);
    }
    return result;
}

} // namespace task
} // namespace paper
