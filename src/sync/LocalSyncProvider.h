#pragma once

#include "SyncProvider.h"

namespace paper::sync {

/**
 * 本地文件系统后端：把某个目录当作"远端"来验证整条同步链路（离线队列、
 * 乐观锁冲突检测、拉取/推送）。真实云后端实现同一接口即可无缝替换。
 */
class LocalSyncProvider : public SyncProvider {
public:
    explicit LocalSyncProvider(QString rootDir);
    ~LocalSyncProvider() override = default;

    QString name() const override;
    bool ping() override;
    QVector<RemoteFile> list() override;
    RemoteFile fetch(const QString& path) override;
    bool has(const QString& path) override;
    SyncResult put(const QString& path, const QByteArray& content,
                   qint64 expectedRevision = -1) override;
    bool remove(const QString& path) override;

    QString rootDir() const { return m_rootDir; }

private:
    friend class LocalSyncProviderTest;
    QString statePath() const;
    QVector<RemoteFile> readState() const;
    bool writeState(const QVector<RemoteFile>& files) const;
    static QString normalize(const QString& path);

    QString m_rootDir;
};

} // namespace paper::sync
