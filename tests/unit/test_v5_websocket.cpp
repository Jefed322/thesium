#include <QtTest>

#include "../../src/core/CrdtDocument.h"
#include "../../src/sync/Collaboration.h"
#include "../../src/sync/WebSocketCollaborationProvider.h"

#include <QColor>
#include <QCryptographicHash>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

using namespace paper;
using namespace paper::sync;

namespace {

/** 构造 FIN=1 的文本帧；服务端发给客户端的帧不加 mask。 */
QByteArray makeTextFrame(const QByteArray& payload) {
    QByteArray frame;
    frame.append(static_cast<char>(0x81));
    const int len = payload.size();
    if (len < 126) {
        frame.append(static_cast<char>(len));
    } else if (len <= 0xffff) {
        frame.append(static_cast<char>(126));
        frame.append(static_cast<char>((len >> 8) & 0xff));
        frame.append(static_cast<char>(len & 0xff));
    } else {
        frame.append(static_cast<char>(127));
        for (int i = 7; i >= 0; --i) {
            frame.append(static_cast<char>((static_cast<qlonglong>(len) >> (8 * i)) & 0xff));
        }
    }
    frame.append(payload);
    return frame;
}

/** 从缓冲区解析一帧；返回整帧字节数，0 表示数据尚未到齐。 */
int parseFrame(const QByteArray& buffer, int* headerLen, int* payloadLen, bool* masked,
               int* opcode) {
    if (buffer.size() < 2) return 0;
    const quint8 b0 = static_cast<quint8>(buffer.at(0));
    const quint8 b1 = static_cast<quint8>(buffer.at(1));
    *opcode = b0 & 0x0f;
    *masked = (b1 & 0x80) != 0;
    int len = b1 & 0x7f;
    int offset = 2;
    if (len == 126) {
        if (buffer.size() < 4) return 0;
        len = (static_cast<quint8>(buffer.at(2)) << 8) | static_cast<quint8>(buffer.at(3));
        offset = 4;
    } else if (len == 127) {
        if (buffer.size() < 10) return 0;
        qlonglong big = 0;
        for (int i = 0; i < 8; ++i) {
            big = (big << 8) | static_cast<quint8>(buffer.at(2 + i));
        }
        len = static_cast<int>(big);
        offset = 10;
    }
    const int maskLen = *masked ? 4 : 0;
    if (buffer.size() < offset + maskLen + len) return 0;
    *headerLen = offset + maskLen;
    *payloadLen = len;
    return offset + maskLen + len;
}

/**
 * 最小 RFC6455 服务端：处理握手、解客户端 masked 帧、记录客户端 JSON 消息，
 * 并可发送任意文本帧或主动断开，用于验证 WebSocketCollaborationProvider。
 */
class MockWsServer : public QTcpServer {
public:
    QVector<QString> requestTargets;
    QVector<QJsonObject> received;
    int connectionCount = 0;
    bool autoReplyHello = false;
    QJsonObject helloReply;

    void sendText(const QJsonObject& obj) {
        sendRaw(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    }

    void sendRawText(const QString& text) { sendRaw(text.toUtf8()); }

    void closeClients() {
        for (QTcpSocket* socket : clients) socket->disconnectFromHost();
    }

protected:
    void incomingConnection(qintptr handle) override {
        auto* socket = new QTcpSocket(this);
        if (!socket->setSocketDescriptor(handle)) {
            socket->deleteLater();
            return;
        }
        ++connectionCount;
        buffers_[socket] = QByteArray();
        handshaked_[socket] = false;
        clients.append(socket);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { onReadyRead(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
            clients.removeAll(socket);
            buffers_.remove(socket);
            handshaked_.remove(socket);
            socket->deleteLater();
        });
    }

private:
    QHash<QTcpSocket*, QByteArray> buffers_;
    QHash<QTcpSocket*, bool> handshaked_;
    QVector<QTcpSocket*> clients;

    void sendRaw(const QByteArray& payload) {
        if (clients.isEmpty()) return;
        QTcpSocket* socket = clients.last();
        if (socket->state() != QAbstractSocket::ConnectedState) return;
        socket->write(makeTextFrame(payload));
        socket->flush();
    }

    void onReadyRead(QTcpSocket* socket) {
        buffers_[socket] += socket->readAll();
        QByteArray& buffer = buffers_[socket];

        if (!handshaked_[socket]) {
            const int end = buffer.indexOf("\r\n\r\n");
            if (end < 0) return;
            const QByteArray header = buffer.left(end);
            buffer.remove(0, end + 4);

            const QList<QByteArray> lines = header.split('\n');
            const QList<QByteArray> requestLine =
                lines.isEmpty() ? QList<QByteArray>() : lines.first().split(' ');
            requestTargets.append(QString::fromLatin1(requestLine.value(1)));

            QByteArray key;
            for (const QByteArray& line : lines) {
                const int colon = line.indexOf(':');
                if (colon > 0 && line.left(colon).trimmed().toLower() == "sec-websocket-key") {
                    key = line.mid(colon + 1).trimmed();
                }
            }
            const QByteArray accept = QCryptographicHash::hash(
                key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64();
            const QByteArray response =
                QByteArray("HTTP/1.1 101 Switching Protocols\r\n"
                           "Upgrade: websocket\r\n"
                           "Connection: Upgrade\r\n"
                           "Sec-WebSocket-Accept: ") + accept + "\r\n\r\n";
            socket->write(response);
            socket->flush();
            handshaked_[socket] = true;
            if (autoReplyHello) {
                // v5.7 服务端在握手完成后直接推送 hello（含快照与尾部 ops）。
                socket->write(makeTextFrame(QJsonDocument(helloReply).toJson(QJsonDocument::Compact)));
                socket->flush();
            }
        }

        while (true) {
            int headerLen = 0;
            int payloadLen = 0;
            int opcode = 0;
            bool masked = false;
            const int total = parseFrame(buffer, &headerLen, &payloadLen, &masked, &opcode);
            if (total <= 0) break;

            QByteArray payload = buffer.mid(headerLen, payloadLen);
            if (masked) {
                const QByteArray mask = buffer.mid(headerLen - 4, 4);
                for (int i = 0; i < payload.size(); ++i) {
                    payload[i] = payload.at(i) ^ mask.at(i % 4);
                }
            }
            buffer.remove(0, total);

            if (opcode == 0x8) {  // close
                socket->disconnectFromHost();
                break;
            }
            if (opcode != 0x1) continue;  // 仅处理文本帧

            QJsonParseError error;
            const QJsonDocument doc = QJsonDocument::fromJson(payload, &error);
            if (error.error != QJsonParseError::NoError || !doc.isObject()) continue;
            const QJsonObject obj = doc.object();
            received.append(obj);
            if (autoReplyHello && obj.value(QStringLiteral("type")).toString() ==
                                      QStringLiteral("hello")) {
                sendText(helloReply);
            }
        }
    }
};

WebSocketConfig makeConfig(const MockWsServer& server) {
    WebSocketConfig config;
    config.serverUrl = QStringLiteral("ws://127.0.0.1:%1").arg(server.serverPort());
    config.token = QStringLiteral("tok-123");
    config.userId = QStringLiteral("u1");
    config.displayName = QStringLiteral("User One");
    return config;
}

QJsonObject makeHello(int seq, const QString& text,
                       const QJsonArray& tailOps = QJsonArray(), bool hasMore = false,
                       int snapshotSeq = -1) {
    QJsonObject presence;
    presence.insert(QStringLiteral("userId"), QStringLiteral("bob"));
    presence.insert(QStringLiteral("displayName"), QStringLiteral("Bob"));
    presence.insert(QStringLiteral("color"), QStringLiteral("#ff8800"));
    presence.insert(QStringLiteral("filePath"), QStringLiteral("/paper/main.tex"));
    presence.insert(QStringLiteral("cursorPos"), QJsonValue(3));
    presence.insert(QStringLiteral("anchorPos"), QJsonValue(2));
    presence.insert(QStringLiteral("lastSeenMs"), QJsonValue(1234567890LL));

    QJsonArray presenceArray;
    presenceArray.append(presence);

    QJsonObject snapshot;
    snapshot.insert(QStringLiteral("text"), text);
    snapshot.insert(QStringLiteral("seq"),
                    QJsonValue(snapshotSeq < 0 ? seq : snapshotSeq));

    QJsonObject hello;
    hello.insert(QStringLiteral("type"), QStringLiteral("hello"));
    hello.insert(QStringLiteral("seq"), QJsonValue(seq));
    hello.insert(QStringLiteral("presence"), presenceArray);
    hello.insert(QStringLiteral("snapshot"), snapshot);
    hello.insert(QStringLiteral("ops"), tailOps);
    hello.insert(QStringLiteral("hasMore"), hasMore);
    return hello;
}

const QJsonObject* findMessage(const QVector<QJsonObject>& messages, const QString& type) {
    for (int i = 0; i < messages.size(); ++i) {
        if (messages.at(i).value(QStringLiteral("type")).toString() == type) {
            return &messages.at(i);
        }
    }
    return nullptr;
}

bool waitForSignal(QSignalSpy& spy, int timeoutMs = 3000) {
    return spy.count() > 0 || spy.wait(timeoutMs);
}

}  // namespace

class TestV5WebSocket : public QObject {
    Q_OBJECT

private slots:
    void handshakePath();
    void helloEmitsSnapshotAndConnected();
    void remoteOpsDelivered();
    void submitOperationsSendsFrame();
    void publishPresenceSendsFrame();
    void autoReconnectAfterServerClose();
    void invalidJsonIgnored();
    void helloReplaysOpsTail();
    void uploadSnapshotAndAck();
    void staleSnapshotEmitsRejected();
    void requestSinceSendsHello();
    void snapshotNoticeAppliesText();
};

void TestV5WebSocket::handshakePath() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WebSocketCollaborationProvider provider(makeConfig(server));
    QCOMPARE(provider.name(), QStringLiteral("WebSocket 协作"));
    QVERIFY(!provider.isConnected());

    provider.connectToRoom(QStringLiteral("doc-42"), 5);
    QTRY_VERIFY(!server.requestTargets.isEmpty());

    const QUrl url(QStringLiteral("ws://localhost") + server.requestTargets.first());
    QCOMPARE(url.path(), QStringLiteral("/ws"));
    const QUrlQuery query(url.query());
    QCOMPARE(query.queryItemValue(QStringLiteral("doc")), QStringLiteral("doc-42"));
    QCOMPARE(query.queryItemValue(QStringLiteral("userId")), QStringLiteral("u1"));
    QCOMPARE(query.queryItemValue(QStringLiteral("token")), QStringLiteral("tok-123"));

    // v5.7 把 sinceSeq 放到连接 URL，服务端 hello 直接返回增量，不再多发一次 hello。
    QCOMPARE(query.queryItemValue(QStringLiteral("since")), QStringLiteral("5"));

    provider.disconnectFromRoom();
}

void TestV5WebSocket::helloEmitsSnapshotAndConnected() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(9, QStringLiteral("hello text"));

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    QSignalSpy snapshotSpy(&provider, &WebSocketCollaborationProvider::snapshotReceived);

    QVector<Presence> gotPresence;
    int presenceCalls = 0;
    connect(&provider, &WebSocketCollaborationProvider::presenceReceived,
            [&](const QVector<Presence>& list) {
                ++presenceCalls;
                gotPresence = list;
            });

    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));
    QVERIFY(provider.isConnected());

    QCOMPARE(snapshotSpy.count(), 1);
    QCOMPARE(snapshotSpy.at(0).at(0).toString(), QStringLiteral("hello text"));
    QCOMPARE(snapshotSpy.at(0).at(1).toLongLong(), 9LL);

    QCOMPARE(presenceCalls, 1);
    QCOMPARE(gotPresence.size(), 1);
    QCOMPARE(gotPresence.at(0).userId, QStringLiteral("bob"));
    QCOMPARE(gotPresence.at(0).color.name(), QStringLiteral("#ff8800"));
    QCOMPARE(gotPresence.at(0).cursorPos, 3);
    QCOMPARE(gotPresence.at(0).lastSeenMs, 1234567890LL);

    provider.disconnectFromRoom();
}

void TestV5WebSocket::remoteOpsDelivered() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);

    QVector<CrdtOperation> gotOps;
    qint64 gotSeq = -1;
    QString gotFrom;
    connect(&provider, &WebSocketCollaborationProvider::opsReceived,
            [&](const QVector<CrdtOperation>& ops, qint64 seq, const QString& from) {
                gotOps = ops;
                gotSeq = seq;
                gotFrom = from;
            });

    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("abc"));
    const QVector<CrdtOperation> ops = doc.localReplace(1, 0, QStringLiteral("X"));

    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("ops"));
    frame.insert(QStringLiteral("ops"), CrdtDocument::toJsonArray(ops));
    frame.insert(QStringLiteral("seq"), QJsonValue(7));
    frame.insert(QStringLiteral("from"), QStringLiteral("bob"));
    server.sendText(frame);

    QTRY_VERIFY(!gotOps.isEmpty());
    QCOMPARE(gotSeq, 7LL);
    QCOMPARE(gotFrom, QStringLiteral("bob"));
    QCOMPARE(gotOps.size(), ops.size());
    QCOMPARE(gotOps.at(0).id.toString(), ops.at(0).id.toString());

    // 服务端若把本地自己提交的 ops 回传，客户端应过滤，不产生 opsReceived。
    gotOps.clear();
    QJsonObject selfFrame = frame;
    selfFrame.insert(QStringLiteral("from"), QStringLiteral("u1"));
    server.sendText(selfFrame);
    QTest::qWait(100);
    QVERIFY(gotOps.isEmpty());

    provider.disconnectFromRoom();
}

void TestV5WebSocket::submitOperationsSendsFrame() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("abc"));
    const QVector<CrdtOperation> ops = doc.localReplace(1, 0, QStringLiteral("X"));

    provider.submitOperations(ops);
    QTRY_VERIFY(findMessage(server.received, QStringLiteral("ops")) != nullptr);
    const QJsonObject* message = findMessage(server.received, QStringLiteral("ops"));
    QCOMPARE(message->value(QStringLiteral("ops")).toArray().size(), ops.size());

    provider.disconnectFromRoom();
}

void TestV5WebSocket::publishPresenceSendsFrame() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    Presence presence;
    presence.userId = QStringLiteral("u1");
    presence.displayName = QStringLiteral("User One");
    presence.color = QColor(QStringLiteral("#ff8800"));
    presence.filePath = QStringLiteral("/paper/main.tex");
    presence.cursorPos = 12;
    presence.anchorPos = 8;
    presence.lastSeenMs = 1234567890LL;
    provider.publishPresence(presence);

    QTRY_VERIFY(findMessage(server.received, QStringLiteral("presence")) != nullptr);
    const QJsonObject* message = findMessage(server.received, QStringLiteral("presence"));
    QCOMPARE(message->value(QStringLiteral("userId")).toString(), QStringLiteral("u1"));
    QCOMPARE(message->value(QStringLiteral("displayName")).toString(),
             QStringLiteral("User One"));
    QCOMPARE(message->value(QStringLiteral("color")).toString(), QStringLiteral("#ff8800"));
    QCOMPARE(message->value(QStringLiteral("filePath")).toString(),
             QStringLiteral("/paper/main.tex"));
    QCOMPARE(message->value(QStringLiteral("cursorPos")).toDouble(), 12.0);
    QCOMPARE(message->value(QStringLiteral("anchorPos")).toDouble(), 8.0);
    QCOMPARE(message->value(QStringLiteral("lastSeenMs")).toDouble(), 1234567890.0);

    provider.disconnectFromRoom();
}

void TestV5WebSocket::autoReconnectAfterServerClose() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    provider.connectToRoom(QStringLiteral("doc-1"));
    QTRY_VERIFY(server.connectionCount >= 1);

    QSignalSpy disconnectedSpy(&provider, &WebSocketCollaborationProvider::disconnected);
    server.closeClients();
    QVERIFY(waitForSignal(disconnectedSpy));

    // 显式断开不应重连；这里由网络断开触发，短时间内应出现第二次连接。
    QTRY_VERIFY_WITH_TIMEOUT(server.connectionCount >= 2, 3000);
    provider.disconnectFromRoom();
}

void TestV5WebSocket::invalidJsonIgnored() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    QSignalSpy errorSpy(&provider, &WebSocketCollaborationProvider::errorOccurred);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    server.sendRawText(QStringLiteral("{not valid json"));
    QVERIFY(waitForSignal(errorSpy));

    // 无效帧之后连接仍能正常处理合法消息，不崩溃。
    QVector<CrdtOperation> gotOps;
    connect(&provider, &WebSocketCollaborationProvider::opsReceived,
            [&](const QVector<CrdtOperation>& ops, qint64, const QString&) { gotOps = ops; });
    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("abc"));
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("ops"));
    frame.insert(QStringLiteral("ops"),
                 CrdtDocument::toJsonArray(doc.localReplace(1, 0, QStringLiteral("X"))));
    frame.insert(QStringLiteral("seq"), QJsonValue(2));
    frame.insert(QStringLiteral("from"), QStringLiteral("bob"));
    server.sendText(frame);
    QTRY_VERIFY(!gotOps.isEmpty());

    provider.disconnectFromRoom();
}

void TestV5WebSocket::helloReplaysOpsTail() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;

    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("abc"));
    const QVector<CrdtOperation> localOps = doc.localReplace(1, 0, QStringLiteral("X"));
    const QJsonArray encoded = CrdtDocument::toJsonArray(localOps);
    QJsonArray tail;
    QJsonObject first = encoded.at(0).toObject();
    first.insert(QStringLiteral("seq"), QJsonValue(5));
    tail.append(first);
    QJsonObject second = QJsonObject(first);
    second.insert(QStringLiteral("seq"), QJsonValue(6));
    tail.append(second);
    server.helloReply = makeHello(6, QStringLiteral("abc"), tail, false, 4);

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    int opsCalls = 0;
    int opsCount = 0;
    connect(&provider, &WebSocketCollaborationProvider::opsReceived,
            [&](const QVector<CrdtOperation>& ops, qint64, const QString&) {
                ++opsCalls;
                opsCount = ops.size();
            });
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    QCOMPARE(opsCalls, 1);
    QCOMPARE(opsCount, 2);
    QCOMPARE(provider.resumeSeq(), 6LL);
    provider.disconnectFromRoom();
}

void TestV5WebSocket::uploadSnapshotAndAck() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QStringLiteral("a"));

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("a"));
    provider.submitOperations(doc.localReplace(1, 0, QStringLiteral("b")));
    QVERIFY(!provider.isIdle());
    QTRY_VERIFY(findMessage(server.received, QStringLiteral("ops")) != nullptr);
    QVERIFY(findMessage(server.received, QStringLiteral("ops"))
                ->value(QStringLiteral("ack")).toBool());

    QVERIFY(provider.uploadSnapshot(QStringLiteral("ab"), 2));
    QTRY_VERIFY(findMessage(server.received, QStringLiteral("snapshot")) != nullptr);
    const QJsonObject* snapshot = findMessage(server.received, QStringLiteral("snapshot"));
    QCOMPARE(snapshot->value(QStringLiteral("text")).toString(), QStringLiteral("ab"));
    QCOMPARE(snapshot->value(QStringLiteral("baseSeq")).toDouble(), 2.0);

    QJsonObject ack;
    ack.insert(QStringLiteral("type"), QStringLiteral("ack"));
    ack.insert(QStringLiteral("seq"), QJsonValue(2));
    server.sendText(ack);
    QTRY_VERIFY(provider.isIdle());
    provider.disconnectFromRoom();
}

void TestV5WebSocket::staleSnapshotEmitsRejected() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QStringLiteral("a"));

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    QSignalSpy rejectedSpy(&provider, &WebSocketCollaborationProvider::snapshotRejected);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    QJsonObject error;
    error.insert(QStringLiteral("type"), QStringLiteral("error"));
    error.insert(QStringLiteral("code"), QStringLiteral("stale_snapshot"));
    error.insert(QStringLiteral("latestSeq"), QJsonValue(7));
    server.sendText(error);
    QVERIFY(waitForSignal(rejectedSpy));
    QCOMPARE(rejectedSpy.at(0).at(0).toLongLong(), 7LL);
    provider.disconnectFromRoom();
}

void TestV5WebSocket::requestSinceSendsHello() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QString());

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    provider.requestOperationsSince(4);
    QTRY_VERIFY(findMessage(server.received, QStringLiteral("hello")) != nullptr);
    QCOMPARE(findMessage(server.received, QStringLiteral("hello"))
                 ->value(QStringLiteral("since")).toDouble(),
             4.0);
    provider.disconnectFromRoom();
}

void TestV5WebSocket::snapshotNoticeAppliesText() {
    MockWsServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.autoReplyHello = true;
    server.helloReply = makeHello(1, QStringLiteral("a"));

    WebSocketCollaborationProvider provider(makeConfig(server));
    QSignalSpy connectedSpy(&provider, &WebSocketCollaborationProvider::connected);
    QSignalSpy snapshotSpy(&provider, &WebSocketCollaborationProvider::snapshotReceived);
    provider.connectToRoom(QStringLiteral("doc-1"));
    QVERIFY(waitForSignal(connectedSpy));

    QJsonObject notice;
    notice.insert(QStringLiteral("type"), QStringLiteral("snapshot"));
    notice.insert(QStringLiteral("seq"), QJsonValue(2));
    notice.insert(QStringLiteral("from"), QStringLiteral("bob"));
    notice.insert(QStringLiteral("text"), QStringLiteral("ab"));
    server.sendText(notice);
    // 第 1 次是 hello 里的初始快照，第 2 次才是广播快照。
    QTRY_VERIFY(snapshotSpy.count() >= 2);
    QCOMPARE(snapshotSpy.at(1).at(0).toString(), QStringLiteral("ab"));
    QCOMPARE(snapshotSpy.at(1).at(1).toLongLong(), 2LL);
    QCOMPARE(provider.resumeSeq(), 2LL);
    provider.disconnectFromRoom();
}

QTEST_MAIN(TestV5WebSocket)
#include "test_v5_websocket.moc"
