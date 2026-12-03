#include "WebSocketCollaborationProvider.h"

#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTimer>
#include <QUrlQuery>

#include <QtWebSockets/QWebSocket>
#include <QtWebSockets/QWebSocketProtocol>

#include <algorithm>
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

qint64 maxOpSeq(const QJsonArray& ops, qint64 fallback) {
    qint64 result = fallback;
    for (const QJsonValue& value : ops) {
        if (!value.isObject()) continue;
        const qint64 seq = valueToInt(value.toObject().value(QStringLiteral("seq")), -1);
        if (seq > result) result = seq;
    }
    return result;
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

QJsonObject presenceToJson(const Presence& presence, const WebSocketConfig& config) {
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

WebSocketCollaborationProvider::WebSocketCollaborationProvider(WebSocketConfig config,
                                                               QObject* parent)
    : QObject(parent), config_(std::move(config)) {
    reconnectTimer_ = new QTimer(this);
    reconnectTimer_->setSingleShot(true);
    connect(reconnectTimer_, &QTimer::timeout,
            this, &WebSocketCollaborationProvider::onReconnectTimer);
}

WebSocketCollaborationProvider::~WebSocketCollaborationProvider() {
    reconnectTimer_->stop();
    if (socket_) {
        socket_->disconnect(this);
        socket_->close();
        delete socket_;
        socket_ = nullptr;
    }
}

QString WebSocketCollaborationProvider::name() const {
    return QStringLiteral("WebSocket 协作");
}

bool WebSocketCollaborationProvider::isConnected() const {
    return socket_ && socket_->state() == QAbstractSocket::ConnectedState;
}

QUrl WebSocketCollaborationProvider::buildUrl() const {
    QString base = config_.serverUrl.trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    if (!base.endsWith(QStringLiteral("/ws"), Qt::CaseInsensitive)) {
        base += QStringLiteral("/ws");
    }

    QUrl url(base);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("doc"), docId_);
    query.addQueryItem(QStringLiteral("userId"), config_.userId);
    query.addQueryItem(QStringLiteral("since"), QString::number(resumeSeq_));
    if (!config_.token.isEmpty()) {
        query.addQueryItem(QStringLiteral("token"), config_.token);
    }
    url.setQuery(query);
    return url;
}

void WebSocketCollaborationProvider::openSocket() {
    if (socket_) {
        socket_->disconnect(this);
        socket_->close();
        delete socket_;  // 仅从 connectToRoom / 重连定时器调用，不在 socket 信号栈内
        socket_ = nullptr;
    }

    socket_ = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    if (config_.ignoreSslErrors) {
        QSslConfiguration ssl = socket_->sslConfiguration();
        ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
        socket_->setSslConfiguration(ssl);
    }

    connect(socket_, &QWebSocket::connected,
            this, &WebSocketCollaborationProvider::onConnected);
    connect(socket_, &QWebSocket::disconnected,
            this, &WebSocketCollaborationProvider::onDisconnected);
    connect(socket_, &QWebSocket::textMessageReceived,
            this, &WebSocketCollaborationProvider::onTextMessageReceived);
    connect(socket_, &QWebSocket::errorOccurred,
            this, &WebSocketCollaborationProvider::onError);

    socket_->open(buildUrl());
}

void WebSocketCollaborationProvider::connectToRoom(const QString& docId, qint64 sinceSeq) {
    docId_ = docId;
    resumeSeq_ = sinceSeq;
    lastSnapshotBaseSeq_ = -1;
    pendingOps_ = 0;
    pendingBatchSizes_.clear();
    intentionalDisconnect_ = false;
    reconnectDelayMs_ = 500;
    reconnectTimer_->stop();
    openSocket();
}

void WebSocketCollaborationProvider::disconnectFromRoom() {
    if (intentionalDisconnect_) return;
    intentionalDisconnect_ = true;
    reconnectTimer_->stop();
    pendingFrames_.clear();
    pendingBatchSizes_.clear();
    pendingOps_ = 0;
    emit disconnected(QStringLiteral("主动断开"));
    if (socket_ && socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->close();
    }
}

void WebSocketCollaborationProvider::submitOperations(
    const QVector<paper::CrdtOperation>& ops) {
    if (ops.isEmpty()) return;
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("ops"));
    obj.insert(QStringLiteral("ops"), paper::CrdtDocument::toJsonArray(ops));
    obj.insert(QStringLiteral("ack"), true);
    pendingBatchSizes_.append(ops.size());
    pendingOps_ += ops.size();
    enqueueOrSend(obj);
}

void WebSocketCollaborationProvider::publishPresence(const Presence& presence) {
    QJsonObject obj = presenceToJson(presence, config_);
    obj.insert(QStringLiteral("type"), QStringLiteral("presence"));
    enqueueOrSend(obj);
}

bool WebSocketCollaborationProvider::uploadSnapshot(const QString& text, qint64 baseSeq) {
    if (!isConnected() || baseSeq < 0) return false;
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("snapshot"));
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("baseSeq"), QJsonValue(baseSeq));
    lastSnapshotBaseSeq_ = baseSeq;
    sendJson(obj);
    return true;
}

void WebSocketCollaborationProvider::requestOperationsSince(qint64 since) {
    QJsonObject hello;
    hello.insert(QStringLiteral("type"), QStringLiteral("hello"));
    hello.insert(QStringLiteral("since"), QJsonValue(qMax<qint64>(0, since)));
    sendJson(hello);
}

void WebSocketCollaborationProvider::resync() {
    resumeSeq_ = 0;
    lastSnapshotBaseSeq_ = -1;
    reconnectTimer_->stop();
    if (socket_ && socket_->state() != QAbstractSocket::UnconnectedState) {
        socket_->close();  // 触发 onDisconnected 后按退避重连，url 中 since=0
    } else {
        openSocket();
    }
}

void WebSocketCollaborationProvider::sendJson(const QJsonObject& obj) {
    if (!socket_ || socket_->state() != QAbstractSocket::ConnectedState) return;
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    socket_->sendTextMessage(QString::fromUtf8(payload));
}

void WebSocketCollaborationProvider::enqueueOrSend(const QJsonObject& obj) {
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    if (socket_ && socket_->state() == QAbstractSocket::ConnectedState) {
        socket_->sendTextMessage(QString::fromUtf8(payload));
    } else {
        pendingFrames_.append(payload);
    }
}

void WebSocketCollaborationProvider::flushPending() {
    if (pendingFrames_.isEmpty()) return;
    for (const QByteArray& payload : pendingFrames_) {
        socket_->sendTextMessage(QString::fromUtf8(payload));
    }
    pendingFrames_.clear();
}

void WebSocketCollaborationProvider::onConnected() {
    reconnectDelayMs_ = 500;
    // v5.7 服务端在 hello 中直接带快照与尾部 ops，不再需要额外的 hello 请求。
    // 旧服务端兼容在 handleHello 中按“无 ops 字段”触发增量请求。
    flushPending();
}

void WebSocketCollaborationProvider::onDisconnected() {
    if (intentionalDisconnect_) return;
    const QString reason = socket_ ? socket_->errorString() : QString();
    emit disconnected(reason.isEmpty() ? QStringLiteral("连接已断开") : reason);
    scheduleReconnect();
}

void WebSocketCollaborationProvider::onError(QAbstractSocket::SocketError error) {
    Q_UNUSED(error);
    const QString message = socket_ ? socket_->errorString() : QString();
    emit errorOccurred(message.isEmpty() ? QStringLiteral("WebSocket 错误") : message);
}

void WebSocketCollaborationProvider::onTextMessageReceived(const QString& message) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        emit errorOccurred(QStringLiteral("收到无效 JSON 消息"));
        return;
    }

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("hello")) {
        handleHello(obj);
    } else if (type == QStringLiteral("ops")) {
        handleOps(obj);
    } else if (type == QStringLiteral("presence")) {
        handlePresence(obj);
    } else if (type == QStringLiteral("ack")) {
        handleAck(obj);
    } else if (type == QStringLiteral("snapshot")) {
        handleSnapshotNotice(obj);
    } else if (type == QStringLiteral("error")) {
        handleServerError(obj);
    }
    // type 缺失或未知时忽略。
}

void WebSocketCollaborationProvider::handleHello(const QJsonObject& obj) {
    const qint64 helloSeq = valueToInt(obj.value(QStringLiteral("seq")));

    const QJsonArray presenceArray = obj.value(QStringLiteral("presence")).toArray();
    if (!presenceArray.isEmpty()) {
        QVector<Presence> list;
        list.reserve(presenceArray.size());
        for (const QJsonValue& value : presenceArray) {
            if (value.isObject()) list.append(presenceFromJson(value.toObject()));
        }
        emit presenceReceived(list);
    }

    const QJsonValue snapshotValue = obj.value(QStringLiteral("snapshot"));
    if (snapshotValue.isObject()) {
        const QJsonObject snapshot = snapshotValue.toObject();
        const qint64 snapshotSeq = valueToInt(snapshot.value(QStringLiteral("seq")));
        if (snapshotSeq > resumeSeq_) resumeSeq_ = snapshotSeq;
        emit snapshotReceived(snapshot.value(QStringLiteral("text")).toString(), snapshotSeq);
    }

    if (obj.contains(QStringLiteral("ops"))) {
        // v5.7：hello 直接携带快照之后的尾部 ops。
        const QJsonArray opsArray = obj.value(QStringLiteral("ops")).toArray();
        const qint64 nextSeq = maxOpSeq(opsArray, helloSeq);
        if (!opsArray.isEmpty()) {
            emit opsReceived(paper::CrdtDocument::fromJsonArray(opsArray), helloSeq, QString());
        }
        if (helloSeq > resumeSeq_) resumeSeq_ = helloSeq;
        if (obj.value(QStringLiteral("hasMore")).toBool()) {
            requestOperationsSince(nextSeq);
            if (nextSeq < resumeSeq_) resumeSeq_ = nextSeq;
        }
    } else {
        // 兼容 v5.0–v5.6：hello 不含 ops，主动按快照基线拉增量。
        requestOperationsSince(resumeSeq_);
    }

    emit connected();
}

void WebSocketCollaborationProvider::handleOps(const QJsonObject& obj) {
    const qint64 seq = valueToInt(obj.value(QStringLiteral("seq")));
    const QJsonArray ops = obj.value(QStringLiteral("ops")).toArray();
    const qint64 nextSeq = maxOpSeq(ops, seq);
    const bool hasMore = obj.value(QStringLiteral("hasMore")).toBool();

    // 自己提交的 ops 即使被服务端回传也过滤掉。
    const QString from = obj.value(QStringLiteral("from")).toString();
    if (!from.isEmpty() && from == config_.userId) {
        if (hasMore) requestOperationsSince(nextSeq);
        else if (seq > resumeSeq_) resumeSeq_ = seq;
        return;
    }

    if (hasMore) {
        requestOperationsSince(nextSeq);
        if (nextSeq > resumeSeq_) resumeSeq_ = nextSeq;
    } else if (seq > resumeSeq_) {
        resumeSeq_ = seq;
    }

    if (ops.isEmpty()) return;
    emit opsReceived(paper::CrdtDocument::fromJsonArray(ops), seq, from);
}

void WebSocketCollaborationProvider::handlePresence(const QJsonObject& obj) {
    const QJsonArray presenceArray = obj.value(QStringLiteral("presence")).toArray();
    QVector<Presence> list;
    list.reserve(presenceArray.size());
    for (const QJsonValue& value : presenceArray) {
        if (value.isObject()) list.append(presenceFromJson(value.toObject()));
    }
    emit presenceReceived(list);
}

void WebSocketCollaborationProvider::handleAck(const QJsonObject& obj) {
    const qint64 seq = valueToInt(obj.value(QStringLiteral("seq")));
    if (seq > resumeSeq_) resumeSeq_ = seq;
    if (!pendingBatchSizes_.isEmpty()) {
        pendingOps_ -= pendingBatchSizes_.front();
        pendingBatchSizes_.removeFirst();
    }
    if (pendingOps_ < 0) pendingOps_ = 0;
    emit operationsAcknowledged(seq);
}

void WebSocketCollaborationProvider::handleSnapshotNotice(const QJsonObject& obj) {
    const qint64 seq = valueToInt(obj.value(QStringLiteral("seq")));
    if (seq > resumeSeq_) resumeSeq_ = seq;
    // v5.7 广播带 text：其他客户端据此重置 CRDT 基线；
    // 旧服务端只广播 seq，交给上层仅推进基线。
    if (obj.contains(QStringLiteral("text"))) {
        emit snapshotReceived(obj.value(QStringLiteral("text")).toString(), seq);
    } else {
        emit baselineUpdated(seq);
    }
}

void WebSocketCollaborationProvider::handleServerError(const QJsonObject& obj) {
    const QString code = obj.value(QStringLiteral("code")).toString();
    const QString message = obj.value(QStringLiteral("error")).toString();
    if (code == QStringLiteral("stale_snapshot")) {
        const qint64 latestSeq = valueToInt(obj.value(QStringLiteral("latestSeq")));
        emit snapshotRejected(latestSeq);
        return;
    }
    emit errorOccurred(message.isEmpty() ? QStringLiteral("协作服务返回错误") : message);
}

void WebSocketCollaborationProvider::scheduleReconnect() {
    if (intentionalDisconnect_ || reconnectTimer_->isActive()) return;
    reconnectTimer_->start(reconnectDelayMs_);
    reconnectDelayMs_ = std::min(reconnectDelayMs_ * 2, 30000);
}

void WebSocketCollaborationProvider::onReconnectTimer() {
    if (intentionalDisconnect_ || docId_.isEmpty()) return;
    openSocket();
}

}  // namespace paper::sync