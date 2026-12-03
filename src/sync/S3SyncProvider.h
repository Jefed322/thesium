#pragma once

#include "HttpSyncSupport.h"
#include "SyncProvider.h"

#include <QByteArray>
#include <QPair>
#include <QString>
#include <QVector>

class QNetworkAccessManager;

namespace paper::sync {

/** S3 兼容存储配置。使用 AWS Signature V4 签名，无需额外依赖。 */
struct S3Config {
    QString endpoint;       // 例如 http://127.0.0.1:9000 或 https://s3.amazonaws.com
    QString region;         // us-east-1
    QString bucket;
    QString accessKey;
    QString secretKey;
    QString sessionToken;   // STS 会话令牌，可空
    QString prefix;         // 对象键前缀，如 PaperStudio/，可空
    bool usePathStyle = true;
    bool ignoreSslErrors = false;
    int timeoutMs = 15000;
};

/** Amazon S3 / MinIO 等 S3 兼容后端的同步实现。 */
class S3SyncProvider : public SyncProvider {
public:
    explicit S3SyncProvider(S3Config config);
    ~S3SyncProvider() override;

    QString name() const override;
    bool ping() override;
    QVector<RemoteFile> list() override;
    RemoteFile fetch(const QString& path) override;
    bool has(const QString& path) override;
    SyncResult put(const QString& path, const QByteArray& content,
                   qint64 expectedRevision = -1) override;
    bool remove(const QString& path) override;

private:
    QString normalizedPrefix() const;
    QString objectPath(const QString& key) const;
    QString bucketPath() const;

    HttpReply send(const QByteArray& method, const QString& canonicalUri,
                   const QVector<QPair<QString, QString>>& query = {},
                   const QByteArray& body = QByteArray(),
                   const QByteArray& ifMatch = QByteArray());
    HttpReply headObject(const QString& key);

    S3Config m_config;
    QNetworkAccessManager* m_nam = nullptr;
};

} // namespace paper::sync
