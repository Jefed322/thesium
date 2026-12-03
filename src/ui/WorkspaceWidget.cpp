#include "WorkspaceWidget.h"

#include "DocumentSession.h"
#include "SessionRegistry.h"

#include <QAction>
#include <QInputDialog>
#include <QMenu>
#include <QPoint>
#include <QTabBar>
#include <QWidget>

namespace paper {

WorkspaceWidget::WorkspaceWidget(task::SessionRegistry* registry, task::TaskStore* store,
                                 QWidget* parent)
    : QTabWidget(parent), m_registry(registry), m_store(store) {
    setTabsClosable(true);
    setMovable(false);
    setDocumentMode(true);
    tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this, &QTabWidget::currentChanged,
            this, &WorkspaceWidget::onCurrentChanged);
    connect(this, &QTabWidget::tabCloseRequested,
            this, &WorkspaceWidget::onTabCloseRequested);
    connect(tabBar(), &QTabBar::customContextMenuRequested,
            this, &WorkspaceWidget::onTabContextMenu);
}

WorkspaceWidget::~WorkspaceWidget() = default;

int WorkspaceWidget::indexOfDocument(int docId) const {
    if (docId <= 0) return -1;
    for (int i = 0; i < count(); ++i) {
        if (tabBar()->tabData(i).toInt() == docId) return i;
    }
    return -1;
}

task::DocumentSession* WorkspaceWidget::sessionAt(int index) const {
    if (index < 0 || index >= count()) return nullptr;
    const int docId = tabBar()->tabData(index).toInt();
    return m_registry ? m_registry->session(docId) : nullptr;
}

task::DocumentSession* WorkspaceWidget::currentSession() const {
    return sessionAt(currentIndex());
}

int WorkspaceWidget::currentDocumentId() const {
    if (currentIndex() < 0) return 0;
    return tabBar()->tabData(currentIndex()).toInt();
}

void WorkspaceWidget::relabel(int index) {
    if (index < 0 || index >= count()) return;
    task::DocumentSession* session = sessionAt(index);
    if (!session) return;
    const QString dirtyMark = session->isDirty() ? QStringLiteral(" *") : QString();
    setTabText(index, session->displayName() + dirtyMark);
    setTabToolTip(index, session->path());
}

void WorkspaceWidget::addSession(task::DocumentSession* session) {
    if (!session) return;
    const int docId = session->id();
    if (indexOfDocument(docId) >= 0) {
        setActive(docId);
        return;
    }
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("documentPage_") + QString::number(docId));
    const int index = addTab(page, session->displayName());
    tabBar()->setTabData(index, docId);
    relabel(index);
    setActive(docId);
}

void WorkspaceWidget::removeSession(int docId) {
    const int index = indexOfDocument(docId);
    if (index < 0) return;
    m_updating = true;
    removeTab(index);
    m_updating = false;
    if (currentIndex() >= 0) relabel(currentIndex());
}

void WorkspaceWidget::setActive(int docId) {
    const int index = indexOfDocument(docId);
    if (index < 0) return;
    if (m_registry) m_registry->setActive(docId);
    if (index == currentIndex()) return;
    m_updating = true;
    blockSignals(true);
    setCurrentIndex(index);
    blockSignals(false);
    m_updating = false;
    relabel(index);
}

void WorkspaceWidget::updateDirty(int docId, bool dirty) {
    if (m_registry) {
        if (task::DocumentSession* session = m_registry->session(docId)) {
            session->setDirty(dirty);
        }
    }
    relabel(indexOfDocument(docId));
}

void WorkspaceWidget::onCurrentChanged(int index) {
    if (m_updating || index < 0) return;
    const int docId = tabBar()->tabData(index).toInt();
    if (m_registry) m_registry->setActive(docId);
    Q_EMIT documentActivated(QString::number(docId));
}

void WorkspaceWidget::associateTask(task::DocumentSession* session) {
    if (!session || !m_store) return;
    bool ok = false;
    const int taskId = QInputDialog::getInt(
        this, QStringLiteral("Associate Task"), QStringLiteral("Task ID:"),
        0, 1, 2147483647, 1, &ok);
    if (!ok || taskId <= 0) return;

    task::DocumentRecord document = m_store->findDocumentByPath(session->path());
    if (document.id <= 0 && m_store->isOpen()) {
        document.path = session->path();
        document.kind = session->kind();
        document.title = session->displayName();
        document.id = m_store->createDocument(document);
    }
    if (document.id > 0) {
        m_store->link(taskId, document.id, QStringLiteral("reference"));
    }
}

void WorkspaceWidget::closeDocument(int docId) {
    if (m_registry) m_registry->close(docId);
    removeSession(docId);
    Q_EMIT documentCloseRequested(docId);
}

void WorkspaceWidget::closeOtherDocuments(int docId) {
    QVector<int> toClose;
    for (int i = 0; i < count(); ++i) {
        const int other = tabBar()->tabData(i).toInt();
        if (other != docId) toClose.append(other);
    }
    for (int other : toClose) closeDocument(other);
    setActive(docId);
}

void WorkspaceWidget::onTabCloseRequested(int index) {
    if (index < 0 || index >= count()) return;
    closeDocument(tabBar()->tabData(index).toInt());
}

void WorkspaceWidget::onTabContextMenu(const QPoint& pos) {
    const int index = tabBar()->tabAt(pos);
    if (index < 0) return;
    const int docId = tabBar()->tabData(index).toInt();
    setActive(docId);

    QMenu menu(this);
    QAction* showSource = menu.addAction(QStringLiteral("Show in source"));
    QAction* associate = menu.addAction(QStringLiteral("Associate task..."));
    menu.addSeparator();
    QAction* close = menu.addAction(QStringLiteral("Close"));
    QAction* closeOthers = menu.addAction(QStringLiteral("Close others"));

    QAction* chosen = menu.exec(tabBar()->mapToGlobal(pos));
    if (chosen == showSource) {
        Q_EMIT showInSourceRequested(docId);
    } else if (chosen == associate) {
        associateTask(sessionAt(index));
    } else if (chosen == close) {
        closeDocument(docId);
    } else if (chosen == closeOthers) {
        closeOtherDocuments(docId);
    }
}

} // namespace paper
