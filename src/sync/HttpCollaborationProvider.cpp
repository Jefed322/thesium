#include "HttpCollaborationProvider.h"

#include "HttpSyncSupport.h"

#include <QByteArray>
#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QStringList>
#include <QUrl>

#include <utility>

namespace paper::sync {

namespace {

qint64 valueToInt(const QJsonValue& value, qint64 fallback = 0) {
    if (value.isDouble()) return static_cast<qint64>(value.toDouble());
    if (value.isString()) {
        bool ok = false;
        const qint64 number = value.toString().trimmed().toLongLong(&ok);
        return ok ? number : fallback;
    }
    if (value.isBool()) return value.toBool() ? 1 : 0;
    return fallback;
}

QJsonObject objectFromJson(const QByteArray& body) {
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject()) return {};
    return doc.object();
}

QJsonArray firstArray(const QJsonObject& obj, const QStringList& keys) {
    for (const QString& key : keys) {
        if (obj.value(key).isArray()) return obj.value(key).toArray();
    }
    return {};
}

Presence presenceFromJson(const QJsonObject& obj) {
    Presence presence;
    presence.userId = obj.value(QStringLiteral("userId")).toString();
    presence.displayName = obj.value(QStringLiteral("displayName")).toString();
    const QString color = obj.value(QStringLiteral("color")).toString();
    if (!color.isEmpty()) presence.color = QColor(color);
    presence.filePath = obj.value(QStringLiteral("filePath")).toString();
    presence.cursorPos = static_cast<int>(valueToInt(obj.value(QStringLiteral("cursorPos"))));
    presence.anchorPos = static_cast<int>(valueToInt(obj.value(QStringLiteral("anchorPos"))));
    presence.lastSeenMs = valueToInt(obj.value(QStringLiteral("lastSeenMs")));
    return presence;
}

QJsonObject presenceToJson(const Presence& presence, const CollaborationConfig& config) {
    QJsonObject obj;
    obj.insert(QStringLiteral("userId"),
               presence.userId.isEmpty() ? config.userId : presence.userId);
    obj.insert(QStringLiteral("displayName"),
               presence.displayName.isEmpty() ? config.displayName : presence.displayName);
    const QString color = presence.color.isValid() ? presence.color.name() : config.color;
    obj.insert(QStringLiteral("color"), color);
    obj.insert(QStringLiteral("filePath"), presence.filePath);
    obj.insert(QStringLiteral("cursorPos"), QJsonValue(presence.cursorPos));
    obj.insert(QStringLiteral("anchorPos"), QJsonValue(presence.anchorPos));
    obj.insert(QStringLiteral("lastSeenMs"), QJsonValue(presence.lastSeenMs));
    return obj;
}

}  // namespace

HttpCollaborationProvider::HttpCollaborationProvider(CollaborationConfig config)
    : config_(std::move(config)), nam_(new QNetworkAccessManager()) {}

HttpCollaborationProvider::~HttpCollaborationProvider() { delete nam_; }

QString HttpCollaborationProvider::name() const { return QStringLiteral("HTTP 协作"); }

QNetworkRequest HttpCollaborationProvider::makeRequest(const QString& path,
                                                        const QUrlQuery& query,
                                                        bool jsonContentType) const {
    QString base = config_.serverUrl.trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    const QString pathPart = path.startsWith(QLatin1Char('/'))
                                 ? path
                                 : QString(QLatin1Char('/')) + path;
    QUrl url(base + pathPart);
    if (!query.isEmpty()) url.setQuery(query);

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("Accept", "application/json");
    if (jsonContentType) request.setRawHeader("Content-Type", "application/json");
    if (!config_.token.isEmpty()) {
        request.setRawHeader("Authorization", QByteArray("Bearer ") + config_.token.toUtf8());
    }
    return request;
}

bool HttpCollaborationProvider::ping() {
    const HttpReply reply = httpSend(nam_, makeRequest(QStringLiteral("/api/health"), {}, false),
                                     "GET", {}, config_.timeoutMs, config_.ignoreSslErrors);
    return reply.ok();
}

void HttpCollaborationProvider::publishPresence(const Presence& presence) {
    const QByteArray body = QJsonDocument(presenceToJson(presence, config_)).toJson();
    httpSend(nam_, makeRequest(QStringLiteral("/api/presence"), {}, true),
             "POST", body, config_.timeoutMs, config_.ignoreSslErrors);
}

QVector<Presence> HttpCollaborationProvider::listPresence() {
    return listPresence(config_.userId.isEmpty() ? QStringLiteral("default") : config_.userId);
}

QVector<Presence> HttpCollaborationProvider::listPresence(const QString& docId, QString* error) {
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("doc"), docId);
    const HttpReply reply = httpSend(nam_, makeRequest(QStringLiteral("/api/presence"), query, false),
                                     "GET", {}, config_.timeoutMs, config_.ignoreSslErrors);
    if (!reply.ok()) {
        if (error) {
            const QJsonObject obj = objectFromJson(reply.body);
            *error = obj.value(QStringLiteral("error")).toString();
            if (error->isEmpty()) *error = QStringLiteral("HTTP %1").arg(reply.status);
        }
        return {};
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(reply.body, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (error) *error = QStringLiteral("presence 响应不是合法 JSON");
        return {};
    }

    QJsonArray array;
    if (doc.isArray()) {
        array = doc.array();
    } else if (doc.isObject()) {
        array = firstArray(doc.object(),
                           {QStringLiteral("presence"), QStringLiteral("users"),
                            QStringLiteral("members"), QStringLiteral("data")});
    }
    QVector<Presence> result;
    result.reserve(array.size());
    for (const QJsonValue& value : array) {
        if (value.isObject()) result.append(presenceFromJson(value.toObject()));
    }
    return result;
}

QJsonObject HttpCollaborationProvider::getObject(const QString& path, const QUrlQuery& query,
                                                 QString* error) const {
    const HttpReply reply = httpSend(nam_, makeRequest(path, query, false),
                                     "GET", {}, config_.timeoutMs, config_.ignoreSslErrors);
    if (!reply.ok()) {
        if (error) {
            const QJsonObject obj = objectFromJson(reply.body);
            *error = obj.value(QStringLiteral("error")).toString();
            if (error->isEmpty()) *error = QStringLiteral("HTTP %1").arg(reply.status);
        }
        return {};
    }
    if (error) error->clear();
    return objectFromJson(reply.body);
}

QJsonObject HttpCollaborationProvider::fetchRooms(QString* error) {
    return getObject(QStringLiteral("/api/rooms"), {}, error);
}

QJsonObject HttpCollaborationProvider::fetchMetrics(QString* error) {
    return getObject(QStringLiteral("/api/metrics"), {}, error);
}

QJsonArray HttpCollaborationProvider::fetchAudit(const QString& docId, int limit, QString* error) {
    QUrlQuery query;
    if (!docId.isEmpty()) query.addQueryItem(QStringLiteral("doc"), docId);
    query.addQueryItem(QStringLiteral("limit"), QString::number(qMax(1, limit)));
    const QJsonObject obj = getObject(QStringLiteral("/api/audit"), query, error);
    return obj.value(QStringLiteral("events")).toArray();
}

qint64 HttpCollaborationProvider::submitOperations(
    const QString& docId, const QVector<paper::CrdtOperation>& ops) {
    QJsonObject payload;
    payload.insert(QStringLiteral("doc"), docId);
    payload.insert(QStringLiteral("userId"), config_.userId);
    payload.insert(QStringLiteral("ops"), paper::CrdtDocument::toJsonArray(ops));
    const QByteArray body = QJsonDocument(payload).toJson();

    const HttpReply reply = httpSend(nam_, makeRequest(QStringLiteral("/api/ops"), {}, true),
                                     "POST", body, config_.timeoutMs,
                                     config_.ignoreSslErrors);
    if (!reply.ok()) return 0;
    const QJsonObject obj = objectFromJson(reply.body);
    qint64 seq = valueToInt(obj.value(QStringLiteral("seq")), 0);
    if (seq == 0) seq = valueToInt(obj.value(QStringLiteral("latestSeq")), 0);
    return seq;
}

QVector<paper::CrdtOperation> HttpCollaborationProvider::fetchOperations(
    const QString& docId, qint64 sinceSeq, qint64* latestSeq) {
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("doc"), docId);
    query.addQueryItem(QStringLiteral("since"), QString::number(sinceSeq));
    const HttpReply reply = httpSend(nam_, makeRequest(QStringLiteral("/api/ops"), query, false),
                                     "GET", {}, config_.timeoutMs, config_.ignoreSslErrors);
    if (!reply.ok()) return {};
    const QJsonObject obj = objectFromJson(reply.body);

    qint64 serverSeq = valueToInt(obj.value(QStringLiteral("latestSeq")), sinceSeq);
    if (!obj.contains(QStringLiteral("latestSeq"))) {
        serverSeq = valueToInt(obj.value(QStringLiteral("seq")), sinceSeq);
    }
    if (latestSeq) *latestSeq = serverSeq;

    const QJsonArray ops = firstArray(obj, {QStringLiteral("ops"), QStringLiteral("operations")});
    return paper::CrdtDocument::fromJsonArray(ops);
}

bool HttpCollaborationProvider::uploadSnapshot(const QString& docId, const QString& text,
                                                qint64 baseSeq) {
    QJsonObject payload;
    payload.insert(QStringLiteral("doc"), docId);
    payload.insert(QStringLiteral("userId"), config_.userId);
    payload.insert(QStringLiteral("text"), text);
    payload.insert(QStringLiteral("baseSeq"), QJsonValue(baseSeq));
    const QByteArray body = QJsonDocument(payload).toJson();

    const HttpReply reply = httpSend(nam_, makeRequest(QStringLiteral("/api/snapshot"), {}, true),
                                     "POST", body, config_.timeoutMs,
                                     config_.ignoreSslErrors);
    return reply.ok();
}

bool HttpCollaborationProvider::downloadSnapshot(const QString& docId, QString* text,
                                                  qint64* seq) {
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("doc"), docId);
    const HttpReply reply = httpSend(
        nam_, makeRequest(QStringLiteral("/api/snapshot"), query, false), "GET", {},
        config_.timeoutMs, config_.ignoreSslErrors);
    if (!reply.ok()) return false;

    const QJsonObject obj = objectFromJson(reply.body);
    if (!obj.contains(QStringLiteral("text"))) return false;
    if (text) *text = obj.value(QStringLiteral("text")).toString();
    if (seq) *seq = valueToInt(obj.value(QStringLiteral("seq")), 0);
    return true;
}

}  // namespace paper::sync
