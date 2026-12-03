#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QMap>
#include <QString>

class QNetworkAccessManager;
class QNetworkRequest;

namespace paper::sync {

/** 同步 HTTP 响应（供 WebDAV / S3 / 协作后端共用）。 */
struct HttpReply {
    int status = 0;
    QByteArray body;
    QMap<QByteArray, QByteArray> headers;
    QString error;

    bool ok() const { return status >= 200 && status < 300; }
    QString header(const QByteArray& name) const {
        return QString::fromUtf8(headers.value(name.toLower()));
    }
};

/** 同步发送一个 HTTP 请求；内部用嵌套事件循环等待，调用方须处于有事件循环线程。 */
HttpReply httpSend(QNetworkAccessManager* nam, QNetworkRequest request,
                   const QByteArray& verb, const QByteArray& body,
                   int timeoutMs = 15000, bool ignoreSslErrors = false);

/** 规范化远端相对路径：去前导斜杠、替换反斜杠、拒绝 .. 越界段。 */
QString normalizeRemotePath(const QString& path);

/** 按段做 URI 百分号编码，保留 '/'。 */
QString encodeRemotePath(const QString& path);

/** 把 ETag / VersionId 之类的 opaque 版本标识映射为稳定的 qint64 修订号。 */
qint64 revisionFromEtag(const QString& etag);

/** HTTP Last-Modified / ISO8601 时间解析。 */
qint64 parseHttpDate(const QString& value);

/** 生成 Basic 认证头值。 */
QByteArray basicAuthValue(const QString& user, const QString& password);

} // namespace paper::sync
