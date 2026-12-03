#include <QtTest>

#include "TaskStore.h"
#include "WorkspaceState.h"

#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QVariant>

using namespace paper::task;

class TestTaskStore : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void openCreatesSchemaAndIsIdempotent();
    void projectAndDocumentCrud();
    void taskCrudAndStatus();
    void linksAndDocumentsForTask();
    void workspaceRoundTrip();
    void workspaceJsonRoundTrip();
    void bindingPreventsSqlInjection();
    void migrationKeepsExistingData();

private:
    QString dbPath() const { return m_dir.filePath(QStringLiteral("task.sqlite")); }

    QTemporaryDir m_dir;
};

void TestTaskStore::initTestCase() {
    QVERIFY(m_dir.isValid());
    QVERIFY(QSqlDatabase::drivers().contains(QStringLiteral("QSQLITE")));
}

void TestTaskStore::init() {
    // 每个测试使用独立的数据库文件，避免相互污染。
    QFile::remove(dbPath());
    QFile::remove(dbPath() + QStringLiteral("-wal"));
    QFile::remove(dbPath() + QStringLiteral("-shm"));
}

void TestTaskStore::openCreatesSchemaAndIsIdempotent() {
    TaskStore store(dbPath());
    QVERIFY(store.open());
    QVERIFY(store.isOpen());
    QCOMPARE(store.schemaVersion(), 1);
    QCOMPARE(store.errorString(), QString());

    store.close();
    QVERIFY(!store.isOpen());
    QVERIFY(store.open());
    QCOMPARE(store.schemaVersion(), 1);
    store.close();

    {
        const QString connection = QStringLiteral("task_schema_verify");
        {
            QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
            db.setDatabaseName(dbPath());
            QVERIFY(db.open());
            QSqlQuery query(db);
            QVERIFY(query.exec(QStringLiteral(
                "SELECT name FROM sqlite_master WHERE type = 'table'")));
            QStringList tables;
            while (query.next()) tables.append(query.value(0).toString());
            QVERIFY(tables.contains(QStringLiteral("projects")));
            QVERIFY(tables.contains(QStringLiteral("documents")));
            QVERIFY(tables.contains(QStringLiteral("tasks")));
            QVERIFY(tables.contains(QStringLiteral("task_documents")));
            QVERIFY(tables.contains(QStringLiteral("open_tabs")));
            QVERIFY(tables.contains(QStringLiteral("task_activity")));
            QVERIFY(tables.contains(QStringLiteral("meta")));
        }
        QSqlDatabase::removeDatabase(connection);
    }
}

void TestTaskStore::projectAndDocumentCrud() {
    TaskStore store(dbPath());
    QVERIFY(store.open());

    ProjectRecord project;
    project.name = QStringLiteral("Thesis");
    project.rootPath = QStringLiteral("/tmp/thesis");
    const int projectId = store.createProject(project);
    QVERIFY(projectId > 0);
    QCOMPARE(store.projects().size(), 1);

    DocumentRecord document;
    document.projectId = projectId;
    document.path = QStringLiteral("/tmp/thesis/main.tex");
    document.kind = QStringLiteral("tex");
    document.title = QStringLiteral("Main");
    const int documentId = store.createDocument(document);
    QVERIFY(documentId > 0);
    QCOMPARE(store.document(documentId).path, document.path);
    QCOMPARE(store.findDocumentByPath(document.path).id, documentId);
    QCOMPARE(store.documents(projectId).size(), 1);

    document.id = documentId;
    document.title = QStringLiteral("Renamed");
    QVERIFY(store.updateDocument(document));
    QCOMPARE(store.document(documentId).title, document.title);

    QVERIFY(store.deleteDocument(documentId));
    QCOMPARE(store.document(documentId).id, 0);
}

void TestTaskStore::taskCrudAndStatus() {
    TaskStore store(dbPath());
    QVERIFY(store.open());

    TaskRecord task;
    task.title = QStringLiteral("Write introduction");
    task.status = QStringLiteral("todo");
    task.progress = 10;
    task.dueDate = QStringLiteral("2020-01-01");
    task.priority = 2;
    const int taskId = store.createTask(task);
    QVERIFY(taskId > 0);

    TaskRecord loaded = store.task(taskId);
    QCOMPARE(loaded.title, task.title);
    QCOMPARE(loaded.status, QStringLiteral("todo"));
    QCOMPARE(loaded.progress, 10);
    QCOMPARE(loaded.priority, 2);

    QVERIFY(store.setStatus(taskId, QStringLiteral("doing")));
    QCOMPARE(store.task(taskId).status, QStringLiteral("doing"));
    QVERIFY(!store.setStatus(taskId, QStringLiteral("bogus")));
    QCOMPARE(store.task(taskId).status, QStringLiteral("doing"));

    QVERIFY(store.setProgress(taskId, 250));
    QCOMPARE(store.task(taskId).progress, 100);
    QVERIFY(store.setProgress(taskId, -5));
    QCOMPARE(store.task(taskId).progress, 0);

    loaded = store.task(taskId);
    loaded.title = QStringLiteral("Write conclusion");
    QVERIFY(store.updateTask(loaded));
    QCOMPARE(store.task(taskId).title, loaded.title);
    QCOMPARE(store.tasks().size(), 1);

    QVERIFY(store.recordActivity(taskId, QStringLiteral("status"), QStringLiteral("doing")));
    QCOMPARE(store.activityForTask(taskId).size(), 1);

    QVERIFY(store.deleteTask(taskId));
    QCOMPARE(store.task(taskId).id, 0);
}

void TestTaskStore::linksAndDocumentsForTask() {
    TaskStore store(dbPath());
    QVERIFY(store.open());

    DocumentRecord first;
    first.path = QStringLiteral("/tmp/a.tex");
    const int firstId = store.createDocument(first);
    DocumentRecord second;
    second.path = QStringLiteral("/tmp/b.docx");
    second.kind = QStringLiteral("docx");
    const int secondId = store.createDocument(second);
    QVERIFY(firstId > 0 && secondId > 0);

    TaskRecord task;
    task.title = QStringLiteral("Review");
    const int taskId = store.createTask(task);
    QVERIFY(taskId > 0);

    QVERIFY(store.link(taskId, firstId, QStringLiteral("primary")));
    QVERIFY(store.link(taskId, secondId, QStringLiteral("reference")));
    const QVector<DocumentRecord> linked = store.documentsForTask(taskId);
    QCOMPARE(linked.size(), 2);
    QCOMPARE(linked.first().id, firstId); // primary 优先
    QCOMPARE(store.linkRole(taskId, firstId), QStringLiteral("primary"));
    QCOMPARE(store.taskIdsForDocument(firstId).size(), 1);

    QVERIFY(store.unlink(taskId, secondId));
    QCOMPARE(store.documentsForTask(taskId).size(), 1);

    QVERIFY(store.deleteTask(taskId));
    QCOMPARE(store.documents().size(), 2); // 级联只删除关联，不删除文档
}

void TestTaskStore::workspaceRoundTrip() {
    TaskStore store(dbPath());
    QVERIFY(store.open());

    DocumentRecord first;
    first.path = QStringLiteral("/tmp/first.tex");
    const int firstId = store.createDocument(first);
    DocumentRecord second;
    second.path = QStringLiteral("/tmp/second.tex");
    const int secondId = store.createDocument(second);

    WorkspaceState state;
    state.openDocumentIds = {firstId, secondId};
    state.activeDocumentId = secondId;
    state.lastOpenAt = 9999;

    DocumentTabState firstTab;
    firstTab.mode = QStringLiteral("source");
    firstTab.sourceCursor = 7;
    firstTab.viewCursor = 3;
    firstTab.lastOpenAt = 100;
    state.setTabState(firstId, firstTab);

    DocumentTabState secondTab;
    secondTab.mode = QStringLiteral("visual");
    secondTab.sourceCursor = 11;
    secondTab.viewCursor = 5;
    secondTab.lastOpenAt = 200;
    state.setTabState(secondId, secondTab);

    QVERIFY(store.saveWorkspace(state));
    const WorkspaceState loaded = store.loadWorkspace();
    QCOMPARE(loaded.openDocumentIds.size(), 2);
    QCOMPARE(loaded.activeDocumentId, secondId);
    QCOMPARE(loaded.lastOpenAt, 9999);
    QCOMPARE(loaded.tabState(firstId).mode, QStringLiteral("source"));
    QCOMPARE(loaded.tabState(firstId).sourceCursor, 7);
    QCOMPARE(loaded.tabState(secondId).mode, QStringLiteral("visual"));
    QCOMPARE(loaded.tabState(secondId).viewCursor, 5);

    QVERIFY(store.saveWorkspace(state));
    QCOMPARE(store.loadWorkspace().openDocumentIds.size(), 2);
}

void TestTaskStore::workspaceJsonRoundTrip() {
    WorkspaceState state;
    state.openDocumentIds = {3, 8};
    state.activeDocumentId = 8;
    state.lastOpenAt = 4321;
    DocumentTabState tab;
    tab.mode = QStringLiteral("visual");
    tab.sourceCursor = 19;
    tab.viewCursor = 23;
    tab.lastOpenAt = 321;
    state.setTabState(3, tab);
    state.setTabState(8, tab);

    const QString json = state.toJson();
    QVERIFY(!json.isEmpty());
    const WorkspaceState restored = WorkspaceState::fromJson(json);
    QCOMPARE(restored.openDocumentIds, state.openDocumentIds);
    QCOMPARE(restored.activeDocumentId, state.activeDocumentId);
    QCOMPARE(restored.lastOpenAt, state.lastOpenAt);
    QCOMPARE(restored.tabState(8).sourceCursor, 19);
    QCOMPARE(restored.tabState(8).viewCursor, 23);

    QCOMPARE(WorkspaceState::fromJson(QStringLiteral("not json")).openDocumentIds.size(), 0);
}

void TestTaskStore::bindingPreventsSqlInjection() {
    TaskStore store(dbPath());
    QVERIFY(store.open());

    TaskRecord task;
    task.title = QStringLiteral("x'); DROP TABLE tasks; --");
    const int taskId = store.createTask(task);
    QVERIFY(taskId > 0);
    QCOMPARE(store.task(taskId).title, task.title);
    QCOMPARE(store.tasks().size(), 1);
}

void TestTaskStore::migrationKeepsExistingData() {
    TaskStore store(dbPath());
    for (int i = 0; i < 3; ++i) {
        QVERIFY(store.open());
        QCOMPARE(store.schemaVersion(), 1);
        store.close();
    }

    QVERIFY(store.open());
    TaskRecord task;
    task.title = QStringLiteral("persist");
    const int taskId = store.createTask(task);
    QVERIFY(taskId > 0);
    store.close();

    TaskStore reopened(dbPath());
    QVERIFY(reopened.open());
    QCOMPARE(reopened.schemaVersion(), 1);
    QCOMPARE(reopened.tasks().size(), 1);
    QCOMPARE(reopened.task(taskId).title, task.title);
}

QTEST_MAIN(TestTaskStore)
#include "test_task_store.moc"
