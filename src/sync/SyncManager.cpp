#include "SyncManager.h"

#include <QDateTime>

namespace paper::sync {

SyncManager::SyncManager(QObject* parent) : QObject(parent) {}

void SyncManager::setProvider(SyncProvider* provider) {
    m_provider = provider;
    setState(provider ? SyncState::Idle : SyncState::Idle,
             provider ? QStringLiteral("同步已配置：") + provider->name()
                      : QStringLiteral("同步未配置"));
}

void SyncManager::setState(SyncState state, const QString& message) {
    m_state = state;
    m_lastMessage = message;
    Q_EMIT stateChanged(state, message);
}

void SyncManager::enqueue(const QString& path, const QByteArray& content,
                          qint64 baseRevision) {
    for (PendingChange& c : m_queue) {
        if (c.path == path) {
            c.content = content;
            c.createdMs = QDateTime::currentMSecsSinceEpoch();
            if (baseRevision >= 0) c.baseRevision = baseRevision;
            return;
        }
    }
    PendingChange change;
    change.path = path;
    change.content = content;
    change.baseRevision = baseRevision;
    change.createdMs = QDateTime::currentMSecsSinceEpoch();
    m_queue.append(change);
}

int SyncManager::flush() {
    if (!m_provider) {
        setState(SyncState::Idle, QStringLiteral("同步未配置"));
        return 0;
    }
    if (!m_provider->ping()) {
        setState(SyncState::Offline, QStringLiteral("同步后端不可达，变更已排队"));
        return 0;
    }

    int succeeded = 0;
    QVector<PendingChange> remaining;
    for (const PendingChange& change : m_queue) {
        const SyncResult result = m_provider->put(
            change.path, change.content, change.baseRevision);
        if (result.ok) {
            ++succeeded;
            Q_EMIT synced(change.path);
        } else {
            remaining.append(change);
        }
    }
    m_queue = remaining;

    if (!m_queue.isEmpty()) {
        setState(SyncState::Conflict,
                 QStringLiteral("%1 项冲突待处理").arg(m_queue.size()));
    } else {
        setState(SyncState::UpToDate, QStringLiteral("全部变更已同步"));
    }
    return succeeded;
}

bool SyncManager::pull(const QString& path, QByteArray* outContent, QString* message) {
    if (!m_provider) {
        if (message) *message = QStringLiteral("同步未配置");
        setState(SyncState::Idle, QStringLiteral("同步未配置"));
        return false;
    }
    if (!m_provider->ping()) {
        if (message) *message = QStringLiteral("同步后端不可达");
        setState(SyncState::Offline, QStringLiteral("同步后端不可达"));
        return false;
    }
    const RemoteFile file = m_provider->fetch(path);
    if (file.path.isEmpty()) {
        if (message) *message = QStringLiteral("远端无此文件");
        return false;
    }
    if (outContent) *outContent = file.content;
    if (message) *message = QStringLiteral("已拉取 %1").arg(path);
    setState(SyncState::UpToDate, *message);
    return true;
}

QVector<RemoteFile> SyncManager::listRemote() {
    if (!m_provider || !m_provider->ping()) {
        setState(SyncState::Offline, QStringLiteral("同步后端不可达"));
        return {};
    }
    return m_provider->list();
}

SyncResult SyncManager::syncDocument(const QString& path, const QByteArray& localContent,
                                     qint64 localBaseRevision) {
    if (!m_provider) return {false, QStringLiteral("同步未配置"), {}};
    if (!m_provider->ping()) {
        enqueue(path, localContent, localBaseRevision);
        setState(SyncState::Offline, QStringLiteral("离线：变更已加入队列"));
        return {false, QStringLiteral("离线：变更已加入队列"), {}};
    }

    // 远端修订号与本地基线不一致 = 冲突，交由上层决定（保留本地队列）。
    const RemoteFile remote = m_provider->fetch(path);
    if (remote.path.isEmpty() && localBaseRevision >= 0) {
        enqueue(path, localContent, localBaseRevision);
        setState(SyncState::Conflict, QStringLiteral("远端文件已删除"));
        return {false, QStringLiteral("conflict: 远端文件已删除"), {}};
    }
    if (!remote.path.isEmpty() && localBaseRevision >= 0 &&
        remote.revision != localBaseRevision) {
        enqueue(path, localContent, localBaseRevision);
        setState(SyncState::Conflict,
                 QStringLiteral("冲突：本地基于 r%1，远端已是 r%2")
                     .arg(localBaseRevision).arg(remote.revision));
        return {false, QStringLiteral("conflict: 修订号不一致"), {}};
    }

    const SyncResult result = m_provider->put(path, localContent, localBaseRevision);
    if (result.ok) {
        setState(SyncState::UpToDate, QStringLiteral("已同步 %1").arg(path));
        Q_EMIT synced(path);
    } else {
        setState(result.message.contains(QStringLiteral("conflict"))
                     ? SyncState::Conflict : SyncState::Error,
                 result.message);
    }
    return result;
}

void SyncManager::clearQueue() {
    m_queue.clear();
    setState(SyncState::Idle, QStringLiteral("已清空待同步队列"));
}

} // namespace paper::sync
