#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include "SyncProvider.h"

namespace paper::sync {

enum class SyncState {
    Idle,         // 未配置 / 空闲
    Syncing,      // 正在同步
    UpToDate,     // 已同步
    Offline,      // 后端不可达，变更进入离线队列
    Conflict,     // 检测到修订冲突
    Error,        // 其他错误
};

/** 一条待同步的变更（离线队列项）。 */
struct PendingChange {
    QString path;
    QByteArray content;
    qint64 baseRevision = -1;  // 变更基于的远端修订号，-1 = 未知
    qint64 createdMs = 0;
};

/**
 * 同步管理器：持有 SyncProvider，维护离线变更队列，提供 push/pull/syncAll。
 * 断网时 enqueue 保留变更，恢复后 flush 逐条推送；冲突项保留在队列中等待处理。
 * 未来接入真实云后端只需替换 provider。
 */
class SyncManager : public QObject {
    Q_OBJECT

public:
    explicit SyncManager(QObject* parent = nullptr);

    void setProvider(SyncProvider* provider);
    SyncProvider* provider() const { return m_provider; }

    /** 把本地改动加入队列（不立即推送）。 */
    void enqueue(const QString& path, const QByteArray& content, qint64 baseRevision = -1);

    /** 推送队列中所有变更，返回成功条数；冲突项留在队列。 */
    int flush();

    /** 从远端拉取指定路径的最新内容；返回 false 表示远端无此文件或冲突。 */
    bool pull(const QString& path, QByteArray* outContent, QString* message = nullptr);

    /** 列出远端文件。 */
    QVector<RemoteFile> listRemote();

    /** 同步一个本地路径：先拉取远端，与本地 baseRevision 比较后决定推送或更新。 */
    SyncResult syncDocument(const QString& path, const QByteArray& localContent,
                            qint64 localBaseRevision);

    QVector<PendingChange> pendingChanges() const { return m_queue; }
    int pendingCount() const { return m_queue.size(); }
    void clearQueue();

    SyncState state() const { return m_state; }
    QString lastMessage() const { return m_lastMessage; }
    bool enabled() const { return m_provider != nullptr; }

Q_SIGNALS:
    void stateChanged(paper::sync::SyncState state, const QString& message);
    void synced(const QString& path);

private:
    void setState(SyncState state, const QString& message);

    SyncProvider* m_provider = nullptr;
    QVector<PendingChange> m_queue;
    SyncState m_state = SyncState::Idle;
    QString m_lastMessage;
};

} // namespace paper::sync
