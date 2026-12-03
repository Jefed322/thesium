#include "WebDAVSyncProvider.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QXmlStreamReader>

namespace paper::sync {

namespace {

/** 从 PROPFIND 的多状态响应中抽出的单个资源条目。 */
struct DavEntry {
    QString href;
    QString etag;
    QString lastModified;
    QString contentLength;
    bool isCollection = false;
};

// 用 QXmlStreamReader::name() 得到本地名（去掉 d: 等前缀），兼容不同命名空间前缀。
QVector<DavEntry> parsePropFind(const QByteArray& xml) {
    QVector<DavEntry> entries;
    QXmlStreamReader reader(xml);
    DavEntry current;
    bool inResponse = false;
    bool inProp = false;

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QStringLiteral("response")) {
                current = DavEntry{};
                inResponse = true;
                inProp = false;
            } else if (!inResponse) {
                continue;
            } else if (name == QStringLiteral("propstat")) {
                inProp = false;
            } else if (name == QStringLiteral("prop")) {
                inProp = true;
            } else if (name == QStringLiteral("collection")) {
                current.isCollection = true;
            } else if (name == QStringLiteral("href")) {
                current.href = reader.readElementText().trimmed();
            } else if (inProp && name == QStringLiteral("getetag")) {
                const QString text = reader.readElementText().trimmed();
                if (!text.isEmpty()) current.etag = text;
            } else if (inProp && name == QStringLiteral("getlastmodified")) {
                const QString text = reader.readElementText().trimmed();
                if (!text.isEmpty()) current.lastModified = text;
            } else if (inProp && name == QStringLiteral("getcontentlength")) {
                const QString text = reader.readElementText().trimmed();
                if (!text.isEmpty()) current.contentLength = text;
            }
        } else if (reader.isEndElement()) {
            const QString name = reader.name().toString();
            if (name == QStringLiteral("prop")) {
                inProp = false;
            } else if (name == QStringLiteral("response")) {
                if (!current.href.isEmpty()) entries.append(current);
                inResponse = false;
                inProp = false;
            }
        }
    }
    return entries;
}

/** 从 d:href 反推出相对于配置根 URL 的路径。 */
QString relativeFromHref(const QString& href, const QString& baseUrl) {
    if (href.isEmpty()) return {};
    const QUrl hrefUrl = QUrl::fromEncoded(href.trimmed().toUtf8(), QUrl::TolerantMode);
    QString path = hrefUrl.path(QUrl::FullyDecoded);

    QString basePath = QUrl(baseUrl).path(QUrl::FullyDecoded);
    while (basePath.endsWith(QLatin1Char('/'))) basePath.chop(1);
    if (!basePath.isEmpty() && path.startsWith(basePath, Qt::CaseSensitive)) {
        path = path.mid(basePath.size());
    }
    while (path.startsWith(QLatin1Char('/'))) path.remove(0, 1);
    return normalizeRemotePath(path);
}

/** If-Match 要求带引号的强 ETag。 */
QString ifMatchValue(const QString& etag) {
    QString value = etag.trimmed();
    if (value.startsWith(QStringLiteral("W/"), Qt::CaseInsensitive)) value.remove(0, 2);
    if (!value.startsWith(QLatin1Char('"'))) value = QLatin1Char('"') + value + QLatin1Char('"');
    return value;
}

} // namespace

WebDAVSyncProvider::WebDAVSyncProvider(WebDAVConfig config)
    : m_config(std::move(config)),
      m_nam(new QNetworkAccessManager()) {
}

WebDAVSyncProvider::~WebDAVSyncProvider() {
    delete m_nam;
    m_nam = nullptr;
}

QUrl WebDAVSyncProvider::urlFor(const QString& relativePath) const {
    QString base = m_config.url.trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    const QString encoded = encodeRemotePath(relativePath);
    if (encoded.isEmpty()) return QUrl(base + QStringLiteral("/"));
    return QUrl(base + QStringLiteral("/") + encoded);
}

HttpReply WebDAVSyncProvider::send(const QByteArray& verb, const QString& relativePath,
                                   const QByteArray& body,
                                   const QMap<QByteArray, QByteArray>& extraHeaders) {
    QNetworkRequest request(urlFor(relativePath));
    if (!m_config.bearerToken.isEmpty()) {
        request.setRawHeader("Authorization", "Bearer " + m_config.bearerToken.toUtf8());
    } else if (!m_config.username.isEmpty()) {
        request.setRawHeader("Authorization", basicAuthValue(m_config.username, m_config.password));
    }
    for (auto it = extraHeaders.constBegin(); it != extraHeaders.constEnd(); ++it) {
        request.setRawHeader(it.key(), it.value());
    }
    return httpSend(m_nam, request, verb, body, m_config.timeoutMs, m_config.ignoreSslErrors);
}

QString WebDAVSyncProvider::name() const {
    return QStringLiteral("WebDAV");
}

bool WebDAVSyncProvider::ping() {
    const QMap<QByteArray, QByteArray> headers = {{"Depth", "0"}};
    const HttpReply reply = send("PROPFIND", QString(), QByteArray(), headers);
    return reply.status == 200 || reply.status == 207;
}

QVector<RemoteFile> WebDAVSyncProvider::list() {
    QVector<RemoteFile> result;
    const QMap<QByteArray, QByteArray> headers = {{"Depth", "infinity"}};
    const HttpReply reply = send("PROPFIND", QString(), QByteArray(), headers);
    if (!reply.ok()) return result;

    const QVector<DavEntry> entries = parsePropFind(reply.body);
    for (const DavEntry& entry : entries) {
        if (entry.isCollection) continue;
        const QString relative = relativeFromHref(entry.href, m_config.url);
        if (relative.isEmpty()) continue;

        RemoteFile file;
        file.path = relative;
        file.etag = entry.etag;
        file.revision = revisionFromEtag(entry.etag);
        file.modifiedMs = parseHttpDate(entry.lastModified);
        const HttpReply data = send("GET", relative);
        if (data.ok()) file.content = data.body;
        result.append(file);
    }
    return result;
}

RemoteFile WebDAVSyncProvider::fetch(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return {};

    const QMap<QByteArray, QByteArray> headers = {{"Depth", "0"}};
    const HttpReply meta = send("PROPFIND", key, QByteArray(), headers);
    if (meta.status == 404) return {};

    RemoteFile file;
    file.path = key;
    if (meta.ok()) {
        const QVector<DavEntry> entries = parsePropFind(meta.body);
        for (const DavEntry& entry : entries) {
            if (entry.isCollection) continue;
            file.etag = entry.etag;
            file.revision = revisionFromEtag(entry.etag);
            file.modifiedMs = parseHttpDate(entry.lastModified);
            break;
        }
    }
    const HttpReply data = send("GET", key);
    if (data.status == 404) return {};
    if (data.ok()) file.content = data.body;
    return file;
}

bool WebDAVSyncProvider::has(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return false;
    return send("HEAD", key).ok();
}

SyncResult WebDAVSyncProvider::put(const QString& path, const QByteArray& content,
                                   qint64 expectedRevision) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return {false, QStringLiteral("路径为空"), {}};

    QMap<QByteArray, QByteArray> headers;
    if (expectedRevision >= 0) {
        const HttpReply current = send("HEAD", key);
        qint64 actualRevision = -1;
        QString currentEtag;
        if (current.status == 404) {
            actualRevision = -1;
        } else if (!current.ok()) {
            return {false, current.error.isEmpty() ? QStringLiteral("读取远端版本失败")
                                                   : current.error, {}};
        } else {
            currentEtag = current.header("ETag");
            actualRevision = revisionFromEtag(currentEtag);
        }
        if (actualRevision != expectedRevision) {
            return {false, QStringLiteral("conflict: 远端修订号已变化（期望 %1，实际 %2）")
                               .arg(expectedRevision).arg(actualRevision), {}};
        }
        if (!currentEtag.isEmpty()) {
            headers.insert("If-Match", ifMatchValue(currentEtag).toUtf8());
        }
    }
    headers.insert("Content-Type", "application/octet-stream");

    const HttpReply reply = send("PUT", key, content, headers);
    if (!reply.ok()) {
        if (reply.status == 412) {
            return {false, QStringLiteral("conflict: 服务端 ETag 不匹配"), {}};
        }
        return {false, reply.error.isEmpty() ? QStringLiteral("上传失败") : reply.error, {}};
    }

    // 上传成功后重新取一次元数据，确认服务端已生成新的版本标识。
    send("HEAD", key);
    return {true, QStringLiteral("已推送"), {key}};
}

bool WebDAVSyncProvider::remove(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return false;
    const HttpReply reply = send("DELETE", key);
    return reply.status == 204 || reply.status == 200 || reply.status == 404;
}

} // namespace paper::sync
