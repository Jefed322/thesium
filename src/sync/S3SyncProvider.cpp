#include "S3SyncProvider.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QStringList>
#include <QUrl>
#include <QXmlStreamReader>

#include <algorithm>

namespace paper::sync {

namespace {

QByteArray hmacSha256(const QByteArray& key, const QByteArray& data) {
    // Qt 6 没有 QCryptographicHash::hmac，手写 HMAC-SHA256（RFC 2104）。
    QByteArray normalizedKey = key;
    if (normalizedKey.size() > 64) {
        normalizedKey = QCryptographicHash::hash(normalizedKey, QCryptographicHash::Sha256);
    }
    normalizedKey.resize(64, '\0');
    QByteArray innerPad(64, '\x36');
    QByteArray outerPad(64, '\x5c');
    for (int i = 0; i < 64; ++i) {
        innerPad[i] = static_cast<char>(static_cast<unsigned char>(normalizedKey.at(i)) ^ 0x36);
        outerPad[i] = static_cast<char>(static_cast<unsigned char>(normalizedKey.at(i)) ^ 0x5c);
    }
    const QByteArray inner = QCryptographicHash::hash(
        innerPad + data, QCryptographicHash::Sha256);
    return QCryptographicHash::hash(outerPad + inner, QCryptographicHash::Sha256);
}

QByteArray sha256Hex(const QByteArray& data) {
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

/** 按 AWS 规则编码查询串：键和值分别百分号编码，按编码后的键/值排序。 */
QByteArray canonicalQuery(const QVector<QPair<QString, QString>>& params) {
    QList<QPair<QByteArray, QByteArray>> encoded;
    encoded.reserve(params.size());
    for (const auto& param : params) {
        encoded.append(qMakePair(QUrl::toPercentEncoding(param.first.toUtf8()),
                                 QUrl::toPercentEncoding(param.second.toUtf8())));
    }
    std::sort(encoded.begin(), encoded.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first < b.first;
        return a.second < b.second;
    });
    QStringList parts;
    parts.reserve(encoded.size());
    for (const auto& item : encoded) {
        parts.append(QString::fromLatin1(item.first + QByteArrayLiteral("=") + item.second));
    }
    return parts.join(QLatin1Char('&')).toLatin1();
}

/** 前缀末尾保留 '/'，使对象键与前缀自然拼接。 */
QString encodePrefix(const QString& prefix) {
    QString p = prefix.trimmed();
    while (p.startsWith(QLatin1Char('/'))) p.remove(0, 1);
    if (p.isEmpty()) return {};
    const bool hasTrailingSlash = p.endsWith(QLatin1Char('/'));
    QString encoded = encodeRemotePath(p);
    if (hasTrailingSlash && !encoded.isEmpty()) encoded += QLatin1Char('/');
    return encoded;
}

QString ifMatchValue(const QString& etag) {
    QString value = etag.trimmed();
    if (value.startsWith(QStringLiteral("W/"), Qt::CaseInsensitive)) value.remove(0, 2);
    if (!value.startsWith(QLatin1Char('"'))) value = QLatin1Char('"') + value + QLatin1Char('"');
    return value;
}

struct S3Object {
    QString key;
    QString etag;
    QString lastModified;
    QString size;
};

void parseListResult(const QByteArray& xml, QVector<S3Object>& objects,
                     bool& truncated, QString& nextToken) {
    QXmlStreamReader reader(xml);
    S3Object current;
    bool inContents = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = reader.name().toString();
            if (name == QStringLiteral("Contents")) {
                current = S3Object{};
                inContents = true;
            } else if (name == QStringLiteral("IsTruncated")) {
                truncated = reader.readElementText().trimmed()
                                .compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
            } else if (name == QStringLiteral("NextContinuationToken")) {
                nextToken = reader.readElementText().trimmed();
            } else if (inContents && name == QStringLiteral("Key")) {
                // S3 在 XML 中对 Key 做了 URL 编码，这里还原为真实路径。
                current.key = QUrl::fromPercentEncoding(reader.readElementText().toUtf8());
            } else if (inContents && name == QStringLiteral("ETag")) {
                current.etag = reader.readElementText().trimmed();
            } else if (inContents && name == QStringLiteral("LastModified")) {
                current.lastModified = reader.readElementText().trimmed();
            } else if (inContents && name == QStringLiteral("Size")) {
                current.size = reader.readElementText().trimmed();
            }
        } else if (reader.isEndElement() &&
                   reader.name().toString() == QStringLiteral("Contents")) {
            if (!current.key.isEmpty()) objects.append(current);
            inContents = false;
        }
    }
}

} // namespace

S3SyncProvider::S3SyncProvider(S3Config config)
    : m_config(std::move(config)),
      m_nam(new QNetworkAccessManager()) {
}

S3SyncProvider::~S3SyncProvider() {
    delete m_nam;
    m_nam = nullptr;
}

QString S3SyncProvider::normalizedPrefix() const {
    QString prefix = m_config.prefix.trimmed();
    while (prefix.startsWith(QLatin1Char('/'))) prefix.remove(0, 1);
    if (!prefix.isEmpty() && !prefix.endsWith(QLatin1Char('/'))) prefix += QLatin1Char('/');
    return prefix;
}

QString S3SyncProvider::bucketPath() const {
    return m_config.usePathStyle ? QStringLiteral("/") + m_config.bucket
                                 : QStringLiteral("/");
}

QString S3SyncProvider::objectPath(const QString& key) const {
    const QString encodedPrefix = encodePrefix(normalizedPrefix());
    const QString encodedKey = encodeRemotePath(key);
    if (m_config.usePathStyle) {
        return QStringLiteral("/") + m_config.bucket + QStringLiteral("/") +
               encodedPrefix + encodedKey;
    }
    return QStringLiteral("/") + encodedPrefix + encodedKey;
}

HttpReply S3SyncProvider::send(const QByteArray& method, const QString& canonicalUri,
                               const QVector<QPair<QString, QString>>& query,
                               const QByteArray& body, const QByteArray& ifMatch) {
    const QUrl endpoint(m_config.endpoint);
    QString scheme = endpoint.scheme();
    if (scheme.isEmpty()) scheme = QStringLiteral("https");
    QString authority = endpoint.host();
    const int port = endpoint.port(-1);
    const bool defaultPort = (scheme == QStringLiteral("http") && port == 80) ||
                             (scheme == QStringLiteral("https") && port == 443);
    if (port != -1 && !defaultPort) {
        authority += QStringLiteral(":") + QString::number(port);
    }
    if (!m_config.usePathStyle) {
        authority = m_config.bucket + QStringLiteral(".") + authority;
    }

    const QByteArray payloadHash = sha256Hex(body);
    const QString amzDate = QDateTime::currentDateTimeUtc()
                                .toString(QStringLiteral("yyyyMMddTHHmmss'Z'"));
    const QString scopeDate = amzDate.left(8);

    // 参与签名的头：QMap 自动按小写键名排序，正好满足 CanonicalHeaders 要求。
    QMap<QString, QString> signedHeaders;
    signedHeaders.insert(QStringLiteral("host"), authority);
    signedHeaders.insert(QStringLiteral("x-amz-content-sha256"), QString::fromLatin1(payloadHash));
    signedHeaders.insert(QStringLiteral("x-amz-date"), amzDate);
    if (!m_config.sessionToken.isEmpty()) {
        signedHeaders.insert(QStringLiteral("x-amz-security-token"), m_config.sessionToken);
    }

    QString canonicalHeaders;
    QStringList headerNames;
    for (auto it = signedHeaders.constBegin(); it != signedHeaders.constEnd(); ++it) {
        canonicalHeaders += it.key() + QStringLiteral(":") + it.value().trimmed() +
                            QStringLiteral("\n");
        headerNames.append(it.key());
    }
    const QString signedHeaderList = headerNames.join(QLatin1Char(';'));

    const QByteArray queryString = canonicalQuery(query);
    const QByteArray canonicalRequest =
        method + QByteArrayLiteral("\n") +
        canonicalUri.toUtf8() + QByteArrayLiteral("\n") +
        queryString + QByteArrayLiteral("\n") +
        canonicalHeaders.toUtf8() + QByteArrayLiteral("\n") +
        signedHeaderList.toUtf8() + QByteArrayLiteral("\n") +
        payloadHash;

    const QString scope = QStringLiteral("%1/%2/s3/aws4_request")
                              .arg(scopeDate, m_config.region);
    const QByteArray stringToSign =
        QByteArrayLiteral("AWS4-HMAC-SHA256\n") + amzDate.toUtf8() + QByteArrayLiteral("\n") +
        scope.toUtf8() + QByteArrayLiteral("\n") + sha256Hex(canonicalRequest);

    QByteArray signingKey = hmacSha256(
        QByteArrayLiteral("AWS4") + m_config.secretKey.toUtf8(), scopeDate.toUtf8());
    signingKey = hmacSha256(signingKey, m_config.region.toUtf8());
    signingKey = hmacSha256(signingKey, QByteArrayLiteral("s3"));
    signingKey = hmacSha256(signingKey, QByteArrayLiteral("aws4_request"));
    const QByteArray signature = hmacSha256(signingKey, stringToSign).toHex();

    QString urlString = scheme + QStringLiteral("://") + authority + canonicalUri;
    if (!queryString.isEmpty()) {
        urlString += QStringLiteral("?") + QString::fromLatin1(queryString);
    }
    QNetworkRequest request{QUrl(urlString)};
    request.setRawHeader("Host", authority.toUtf8());
    request.setRawHeader("X-Amz-Content-Sha256", payloadHash);
    request.setRawHeader("X-Amz-Date", amzDate.toUtf8());
    if (!m_config.sessionToken.isEmpty()) {
        request.setRawHeader("X-Amz-Security-Token", m_config.sessionToken.toUtf8());
    }
    const QByteArray authorization =
        QByteArrayLiteral("AWS4-HMAC-SHA256 Credential=") + m_config.accessKey.toUtf8() +
        QByteArrayLiteral("/") + scope.toUtf8() +
        QByteArrayLiteral(", SignedHeaders=") + signedHeaderList.toUtf8() +
        QByteArrayLiteral(", Signature=") + signature;
    request.setRawHeader("Authorization", authorization);
    if (!ifMatch.isEmpty()) request.setRawHeader("If-Match", ifMatch);

    return httpSend(m_nam, request, method, body, m_config.timeoutMs, m_config.ignoreSslErrors);
}

QString S3SyncProvider::name() const {
    return QStringLiteral("S3");
}

bool S3SyncProvider::ping() {
    const QVector<QPair<QString, QString>> query = {
        qMakePair(QStringLiteral("list-type"), QStringLiteral("2")),
        qMakePair(QStringLiteral("max-keys"), QStringLiteral("1")),
        qMakePair(QStringLiteral("prefix"), normalizedPrefix())
    };
    return send("GET", bucketPath(), query).ok();
}

QVector<RemoteFile> S3SyncProvider::list() {
    QVector<RemoteFile> result;
    const QString prefix = normalizedPrefix();
    QString continuationToken;
    for (int page = 0; page < 10; ++page) {
        QVector<QPair<QString, QString>> query = {
            qMakePair(QStringLiteral("list-type"), QStringLiteral("2")),
            qMakePair(QStringLiteral("prefix"), prefix)
        };
        if (!continuationToken.isEmpty()) {
            query.append(qMakePair(QStringLiteral("continuation-token"), continuationToken));
        }
        const HttpReply reply = send("GET", bucketPath(), query);
        if (!reply.ok()) break;

        QVector<S3Object> objects;
        bool truncated = false;
        QString nextToken;
        parseListResult(reply.body, objects, truncated, nextToken);
        for (const S3Object& object : objects) {
            QString relative = object.key;
            if (!prefix.isEmpty() && relative.startsWith(prefix)) {
                relative = relative.mid(prefix.size());
            }
            relative = normalizeRemotePath(relative);
            if (relative.isEmpty()) continue;

            RemoteFile file;
            file.path = relative;
            file.etag = object.etag;
            file.revision = revisionFromEtag(object.etag);
            file.modifiedMs = parseHttpDate(object.lastModified);
            const HttpReply data = send("GET", objectPath(relative));
            if (data.ok()) {
                file.content = data.body;
                if (file.etag.isEmpty()) file.etag = data.header("ETag");
                file.revision = revisionFromEtag(file.etag);
                file.modifiedMs = parseHttpDate(data.header("Last-Modified"));
            }
            result.append(file);
        }
        if (!truncated || nextToken.isEmpty()) break;
        continuationToken = nextToken;
    }
    return result;
}

HttpReply S3SyncProvider::headObject(const QString& key) {
    return send("HEAD", objectPath(key));
}

RemoteFile S3SyncProvider::fetch(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return {};
    const HttpReply reply = send("GET", objectPath(key));
    if (!reply.ok()) return {};

    RemoteFile file;
    file.path = key;
    file.content = reply.body;
    file.etag = reply.header("ETag");
    file.revision = revisionFromEtag(file.etag);
    file.modifiedMs = parseHttpDate(reply.header("Last-Modified"));
    return file;
}

bool S3SyncProvider::has(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return false;
    return headObject(key).ok();
}

SyncResult S3SyncProvider::put(const QString& path, const QByteArray& content,
                               qint64 expectedRevision) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return {false, QStringLiteral("路径为空"), {}};

    QByteArray ifMatch;
    if (expectedRevision >= 0) {
        const HttpReply current = headObject(key);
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
        if (!currentEtag.isEmpty()) ifMatch = ifMatchValue(currentEtag).toUtf8();
    }

    const HttpReply reply = send("PUT", objectPath(key), {}, content, ifMatch);
    if (!reply.ok()) {
        if (reply.status == 412) {
            return {false, QStringLiteral("conflict: 服务端 ETag 不匹配"), {}};
        }
        return {false, reply.error.isEmpty() ? QStringLiteral("上传失败") : reply.error, {}};
    }

    // 上传成功后用 HEAD 取新 ETag（失败不影响写入成功判定）。
    headObject(key);
    return {true, QStringLiteral("已推送"), {key}};
}

bool S3SyncProvider::remove(const QString& path) {
    const QString key = normalizeRemotePath(path);
    if (key.isEmpty()) return false;
    const HttpReply reply = send("DELETE", objectPath(key));
    return reply.status == 204 || reply.status == 200 || reply.status == 404;
}

} // namespace paper::sync
