#pragma once

#include "HttpSyncSupport.h"
#include "SyncProvider.h"

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QUrl>
#include <QVector>

class QNetworkAccessManager;

namespace paper::sync {

/** WebDAV 后端配置。bearerToken 非空时优先使用 Bearer 认证。 */
struct WebDAVConfig {
    QString url;          // 例如 https://dav.example.com/remote.php/dav/files/user/PaperStudio
    QString username;
    QString password;
    QString bearerToken;
    bool ignoreSslErrors = false;
    int timeoutMs = 15000;
};

/**
 * 标准 WebDAV 同步后端。使用 PROPFIND 读取元数据、GET 读取内容、
 * PUT/DELETE 写入，并通过 ETag 实现乐观锁。
 */
class WebDAVSyncProvider : public SyncProvider {
public:
    explicit WebDAVSyncProvider(WebDAVConfig config);
    ~WebDAVSyncProvider() override;

    QString name() const override;
    bool ping() override;
    QVector<RemoteFile> list() override;
    RemoteFile fetch(const QString& path) override;
    bool has(const QString& path) override;
    SyncResult put(const QString& path, const QByteArray& content,
                   qint64 expectedRevision = -1) override;
    bool remove(const QString& path) override;

private:
    QUrl urlFor(const QString& relativePath) const;
    HttpReply send(const QByteArray& verb, const QString& relativePath,
                   const QByteArray& body = QByteArray(),
                   const QMap<QByteArray, QByteArray>& extraHeaders = {});

    WebDAVConfig m_config;
    QNetworkAccessManager* m_nam = nullptr;
};

} // namespace paper::sync
