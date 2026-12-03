#include <QtTest>

#include "../../src/core/CrdtDocument.h"
#include "../../src/sync/Collaboration.h"
#include "../../src/sync/HttpCollaborationProvider.h"

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>

using namespace paper;
using namespace paper::sync;

namespace {

QByteArray jsonBytes(const QJsonObject& obj) { return QJsonDocument(obj).toJson(); }
QByteArray jsonBytes(const QJsonArray& array) { return QJsonDocument(array).toJson(); }

/** 内存中的协作服务 mock：覆盖 /api/health、presence、ops、snapshot 路由。 */
class MockCollabServer : public QTcpServer {
public:
    struct Request {
        QString method;
        QString path;
        QUrlQuery query;
        QByteArray body;
        QMap<QByteArray, QByteArray> headers;
    };

    QVector<Request> requests;
    QJsonArray storedOps;
    QJsonArray storedPresence;
    QString snapshotText;
    qint64 snapshotSeq = 0;
    qint64 seq = 0;

protected:
    void incomingConnection(qintptr handle) override {
        auto* socket = new QTcpSocket(this);
        if (!socket->setSocketDescriptor(handle)) {
            socket->deleteLater();
            return;
        }
        buffers_.insert(socket, QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            buffers_[socket] += socket->readAll();
            QByteArray& buffer = buffers_[socket];
            while (true) {
                const int headerEnd = buffer.indexOf("\r\n\r\n");
                if (headerEnd < 0) break;
                const QList<QByteArray> lines = buffer.left(headerEnd).split('\r\n');
                if (lines.isEmpty()) {
                    buffer.clear();
                    break;
                }

                const QList<QByteArray> requestLine = lines.first().split(' ');
                Request request;
                request.method = QString::fromLatin1(requestLine.value(0));
                const QString target = QString::fromLatin1(requestLine.value(1));
                const QUrl url(QStringLiteral("http://localhost") + target);
                request.path = url.path();
                request.query = QUrlQuery(url.query());
                for (int i = 1; i < lines.size(); ++i) {
                    const int colon = lines.at(i).indexOf(':');
                    if (colon > 0) {
                        request.headers.insert(lines.at(i).left(colon).trimmed().toLower(),
                                               lines.at(i).mid(colon + 1).trimmed());
                    }
                }

                const int contentLength = request.headers.value("content-length").toInt();
                const int bodyStart = headerEnd + 4;
                if (buffer.size() - bodyStart < contentLength) break;
                request.body = buffer.mid(bodyStart, contentLength);
                buffer.remove(0, bodyStart + contentLength);

                requests.append(request);
                handleRequest(socket, request);
                if (buffer.isEmpty()) break;
            }
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

private:
    QHash<QTcpSocket*, QByteArray> buffers_;

    static void respond(QTcpSocket* socket, const QByteArray& body, int status = 200) {
        QByteArray header = "HTTP/1.1 " + QByteArray::number(status) + " OK\r\n";
        header += "Content-Type: application/json\r\n";
        header += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
        header += "Connection: close\r\n\r\n";
        socket->write(header + body);
        socket->flush();
        socket->disconnectFromHost();
    }

    void handleRequest(QTcpSocket* socket, const Request& request) {
        if (request.path == QStringLiteral("/api/health")) {
            QJsonObject obj;
            obj.insert(QStringLiteral("status"), QStringLiteral("ok"));
            respond(socket, jsonBytes(obj));
            return;
        }

        if (request.path == QStringLiteral("/api/ops") && request.method == QStringLiteral("POST")) {
            const QJsonDocument doc = QJsonDocument::fromJson(request.body);
            const QJsonArray ops = doc.isObject() ? doc.object().value(QStringLiteral("ops")).toArray()
                                                  : QJsonArray();
            for (const QJsonValue& op : ops) {
                ++seq;
                storedOps.append(op);
            }
            QJsonObject obj;
            obj.insert(QStringLiteral("ok"), true);
            obj.insert(QStringLiteral("seq"), QJsonValue(seq));
            obj.insert(QStringLiteral("latestSeq"), QJsonValue(seq));
            respond(socket, jsonBytes(obj));
            return;
        }

        if (request.path == QStringLiteral("/api/ops") && request.method == QStringLiteral("GET")) {
            const qint64 since = request.query.queryItemValue(QStringLiteral("since")).toLongLong();
            QJsonArray result;
            for (int i = 0; i < storedOps.size(); ++i) {
                if (static_cast<qint64>(i) + 1 > since) result.append(storedOps.at(i));
            }
            QJsonObject obj;
            obj.insert(QStringLiteral("ops"), result);
            obj.insert(QStringLiteral("latestSeq"), QJsonValue(seq));
            respond(socket, jsonBytes(obj));
            return;
        }

        if (request.path == QStringLiteral("/api/presence") &&
            request.method == QStringLiteral("POST")) {
            const QJsonDocument doc = QJsonDocument::fromJson(request.body);
            const QJsonObject obj = doc.isObject() ? doc.object() : QJsonObject();
            bool replaced = false;
            for (int i = 0; i < storedPresence.size(); ++i) {
                if (storedPresence.at(i).toObject().value(QStringLiteral("userId")).toString() ==
                    obj.value(QStringLiteral("userId")).toString()) {
                    storedPresence[i] = obj;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) storedPresence.append(obj);
            QJsonObject ack;
            ack.insert(QStringLiteral("ok"), true);
            respond(socket, jsonBytes(ack));
            return;
        }

        if (request.path == QStringLiteral("/api/presence") &&
            request.method == QStringLiteral("GET")) {
            respond(socket, jsonBytes(storedPresence));
            return;
        }

        if (request.path == QStringLiteral("/api/snapshot") &&
            request.method == QStringLiteral("POST")) {
            const QJsonDocument doc = QJsonDocument::fromJson(request.body);
            const QJsonObject obj = doc.isObject() ? doc.object() : QJsonObject();
            snapshotText = obj.value(QStringLiteral("text")).toString();
            snapshotSeq = static_cast<qint64>(obj.value(QStringLiteral("baseSeq")).toDouble());
            QJsonObject ack;
            ack.insert(QStringLiteral("ok"), true);
            respond(socket, jsonBytes(ack));
            return;
        }

        if (request.path == QStringLiteral("/api/snapshot") &&
            request.method == QStringLiteral("GET")) {
            QJsonObject obj;
            obj.insert(QStringLiteral("text"), snapshotText);
            obj.insert(QStringLiteral("seq"), QJsonValue(snapshotSeq));
            respond(socket, jsonBytes(obj));
            return;
        }

        QJsonObject error;
        error.insert(QStringLiteral("error"), QStringLiteral("not found"));
        respond(socket, jsonBytes(error), 404);
    }
};

}  // namespace

class TestV4Collab : public QObject {
    Q_OBJECT

private slots:
    void concurrentEditsConverge();
    void concurrentSamePositionConverges();
    void diffCompressesSingleCharInsert();
    void pendingOutOfOrderOps();
    void operationJsonRoundTrip();
    void httpProviderRoundTrip();
    void unreachableServerFailsGracefully();
};

void TestV4Collab::concurrentEditsConverge() {
    const QString seed = QStringLiteral("Hello world");

    // 场景一：两端各做一次本地编辑，交叉投递。
    CrdtDocument a(QStringLiteral("alice"));
    CrdtDocument b(QStringLiteral("bob"));
    a.initialize(seed);
    b.initialize(seed);

    const QVector<CrdtOperation> opsA = a.localReplace(0, 0, QStringLiteral("A"));
    const QVector<CrdtOperation> opsB = b.localReplace(5, 1, QStringLiteral("XYZ"));
    QCOMPARE(a.text(), QStringLiteral("AHello world"));
    QCOMPARE(b.text(), QStringLiteral("HelloXYZworld"));

    a.applyRemote(opsB);
    b.applyRemote(opsA);
    QCOMPARE(a.text(), QStringLiteral("AHelloXYZworld"));
    QCOMPARE(b.text(), a.text());

    // 场景二：其中一端逆序收到另一端的整批操作，仍须收敛。
    CrdtDocument c(QStringLiteral("carol"));
    CrdtDocument d(QStringLiteral("dave"));
    c.initialize(seed);
    d.initialize(seed);
    const QVector<CrdtOperation> opsC = c.localReplace(3, 2, QStringLiteral("cc"));
    const QVector<CrdtOperation> opsD = d.localReplace(1, 1, QStringLiteral("dd"));
    for (int i = opsD.size() - 1; i >= 0; --i) c.applyRemote(opsD.at(i));
    for (const CrdtOperation& op : opsC) d.applyRemote(op);
    QCOMPARE(c.text(), d.text());
    QVERIFY(!c.text().isEmpty());
}

void TestV4Collab::concurrentSamePositionConverges() {
    CrdtDocument a(QStringLiteral("alice"));
    CrdtDocument b(QStringLiteral("bob"));
    a.initialize(QStringLiteral("ab"));
    b.initialize(QStringLiteral("ab"));

    const QVector<CrdtOperation> opsA = a.localReplace(1, 0, QStringLiteral("X"));
    const QVector<CrdtOperation> opsB = b.localReplace(1, 0, QStringLiteral("Y"));
    a.applyRemote(opsB);
    b.applyRemote(opsA);

    QCOMPARE(a.text(), b.text());
    // 同 counter 时 site 字典序大者优先："bob" > "alice"，故 Y 在 X 之前。
    QCOMPARE(a.text(), QStringLiteral("aYXb"));
    QVERIFY(a.text().indexOf(QLatin1Char('Y')) < a.text().indexOf(QLatin1Char('X')));
}

void TestV4Collab::diffCompressesSingleCharInsert() {
    CrdtDocument local(QStringLiteral("alice"));
    local.initialize(QStringLiteral("abc"));
    const QVector<CrdtOperation> ops = local.diffToOperations(QStringLiteral("aXbc"));
    QCOMPARE(ops.size(), 1);
    QCOMPARE(ops.first().kind, CrdtOperation::Kind::Insert);
    QCOMPARE(ops.first().text, QStringLiteral("X"));
    QCOMPARE(local.text(), QStringLiteral("aXbc"));

    CrdtDocument remote(QStringLiteral("bob"));
    remote.initialize(QStringLiteral("abc"));
    QVERIFY(remote.applyRemote(ops));
    QCOMPARE(remote.text(), QStringLiteral("aXbc"));

    // 完全相同不产生操作；替换与删除也能正确压缩，并可投递到同历史副本。
    QVERIFY(local.diffToOperations(QStringLiteral("aXbc")).isEmpty());
    const QVector<CrdtOperation> replaceOps = remote.diffToOperations(QStringLiteral("aYc"));
    QVERIFY(!replaceOps.isEmpty());
    CrdtDocument third(QStringLiteral("carol"));
    third.initialize(QStringLiteral("abc"));
    third.applyRemote(ops);
    QCOMPARE(third.text(), QStringLiteral("aXbc"));
    third.applyRemote(replaceOps);
    QCOMPARE(third.text(), QStringLiteral("aYc"));
}

void TestV4Collab::pendingOutOfOrderOps() {
    // 子先于父到达。
    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("ab"));

    CrdtOperation child;
    child.kind = CrdtOperation::Kind::Insert;
    child.id = CrdtId{QStringLiteral("alice"), 10};
    child.parent = CrdtId{QStringLiteral("alice"), 9};
    child.text = QStringLiteral("Y");
    QVERIFY(!doc.applyRemote(child));
    QCOMPARE(doc.text(), QStringLiteral("ab"));

    CrdtOperation parent;
    parent.kind = CrdtOperation::Kind::Insert;
    parent.id = CrdtId{QStringLiteral("alice"), 9};
    parent.parent = CrdtId{QStringLiteral("seed"), 1};
    parent.text = QStringLiteral("P");
    QVERIFY(doc.applyRemote(parent));
    QCOMPARE(doc.text(), QStringLiteral("abPY"));
    // 重复投递不产生副作用。
    QVERIFY(!doc.applyRemote(parent));
    QCOMPARE(doc.text(), QStringLiteral("abPY"));

    // delete 先于 insert 到达。
    CrdtDocument other(QStringLiteral("bob"));
    other.initialize(QStringLiteral("ab"));
    CrdtOperation deletion;
    deletion.kind = CrdtOperation::Kind::Delete;
    deletion.id = CrdtId{QStringLiteral("bob"), 20};
    deletion.parent = CrdtId{QStringLiteral("alice"), 10};
    QVERIFY(!other.applyRemote(deletion));

    CrdtOperation insertion;
    insertion.kind = CrdtOperation::Kind::Insert;
    insertion.id = CrdtId{QStringLiteral("alice"), 10};
    insertion.parent = CrdtId{QStringLiteral("seed"), 1};
    insertion.text = QStringLiteral("Z");
    QVERIFY(other.applyRemote(insertion));
    QCOMPARE(other.text(), QStringLiteral("ab"));  // Z 到达后立刻被缓存的 delete 删除
}

void TestV4Collab::operationJsonRoundTrip() {
    CrdtOperation insert;
    insert.kind = CrdtOperation::Kind::Insert;
    insert.id = CrdtId{QStringLiteral("alice"), 7};
    insert.parent = CrdtId{QStringLiteral("seed"), 2};
    insert.text = QStringLiteral("你h");
    insert.siteCounter = 7;

    const QJsonObject json = insert.toJson();
    QCOMPARE(json.value(QStringLiteral("kind")).toString(), QStringLiteral("insert"));
    QCOMPARE(json.value(QStringLiteral("site")).toString(), QStringLiteral("alice"));
    QCOMPARE(json.value(QStringLiteral("counter")).toDouble(), 7.0);
    QCOMPARE(json.value(QStringLiteral("parentSite")).toString(), QStringLiteral("seed"));
    QCOMPARE(json.value(QStringLiteral("parentCounter")).toDouble(), 2.0);

    const CrdtOperation back = CrdtOperation::fromJson(json);
    QCOMPARE(back.kind, CrdtOperation::Kind::Insert);
    QCOMPARE(back.id.toString(), insert.id.toString());
    QCOMPARE(back.parent.toString(), insert.parent.toString());
    QCOMPARE(back.text, insert.text);
    QCOMPARE(back.siteCounter, insert.siteCounter);

    CrdtOperation deletion;
    deletion.kind = CrdtOperation::Kind::Delete;
    deletion.id = CrdtId{QStringLiteral("bob"), 12};
    deletion.parent = CrdtId{QStringLiteral("seed"), 3};
    deletion.siteCounter = 12;

    const QJsonArray array = CrdtDocument::toJsonArray({insert, deletion});
    const QVector<CrdtOperation> restored = CrdtDocument::fromJsonArray(array);
    QCOMPARE(restored.size(), 2);
    QCOMPARE(restored.at(0).id.toString(), insert.id.toString());
    QCOMPARE(restored.at(1).kind, CrdtOperation::Kind::Delete);
    QCOMPARE(restored.at(1).parent.toString(), deletion.parent.toString());

    // 容错：仅提供 id / parent 字符串也应能还原。
    QJsonObject minimal;
    minimal.insert(QStringLiteral("kind"), QStringLiteral("insert"));
    minimal.insert(QStringLiteral("id"), QStringLiteral("bob:42"));
    minimal.insert(QStringLiteral("parent"), QStringLiteral("seed:1"));
    minimal.insert(QStringLiteral("text"), QStringLiteral("z"));
    const CrdtOperation parsed = CrdtOperation::fromJson(minimal);
    QCOMPARE(parsed.id.toString(), QStringLiteral("bob:42"));
    QCOMPARE(parsed.parent.toString(), QStringLiteral("seed:1"));
    QCOMPARE(parsed.text, QStringLiteral("z"));
    QCOMPARE(parsed.siteCounter, 42);
}

void TestV4Collab::httpProviderRoundTrip() {
    MockCollabServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    CollaborationConfig config;
    config.serverUrl = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    config.token = QStringLiteral("secret-token");
    config.userId = QStringLiteral("u1");
    config.displayName = QStringLiteral("User One");
    config.timeoutMs = 5000;
    HttpCollaborationProvider provider(config);
    QCOMPARE(provider.name(), QStringLiteral("HTTP 协作"));

    QVERIFY(provider.ping());
    QCOMPARE(server.requests.last().path, QStringLiteral("/api/health"));
    QCOMPARE(server.requests.last().headers.value("authorization"),
             QByteArray("Bearer secret-token"));

    // ops 提交 / 拉取往返
    CrdtDocument doc(QStringLiteral("alice"));
    doc.initialize(QStringLiteral("abc"));
    const QVector<CrdtOperation> ops = doc.localReplace(1, 0, QStringLiteral("X"));
    const qint64 seq = provider.submitOperations(QStringLiteral("doc-1"), ops);
    QCOMPARE(seq, 1);
    QCOMPARE(server.requests.last().headers.value("content-type"), QByteArray("application/json"));
    QCOMPARE(server.requests.last().headers.value("authorization"),
             QByteArray("Bearer secret-token"));

    qint64 latest = -1;
    const QVector<CrdtOperation> fetched = provider.fetchOperations(QStringLiteral("doc-1"), 0, &latest);
    QCOMPARE(latest, seq);
    QCOMPARE(fetched.size(), ops.size());
    QCOMPARE(fetched.at(0).id.toString(), ops.at(0).id.toString());
    QCOMPARE(server.requests.last().query.queryItemValue(QStringLiteral("doc")),
             QStringLiteral("doc-1"));
    QCOMPARE(server.requests.last().query.queryItemValue(QStringLiteral("since")),
             QStringLiteral("0"));

    // 增量拉取：since=seq 之后不再返回任何操作。
    const QVector<CrdtOperation> none = provider.fetchOperations(QStringLiteral("doc-1"), seq, nullptr);
    QVERIFY(none.isEmpty());

    // presence 发布 / 列表
    Presence presence;
    presence.userId = QStringLiteral("u1");
    presence.displayName = QStringLiteral("User One");
    presence.color = QColor(QStringLiteral("#ff8800"));
    presence.filePath = QStringLiteral("/paper/main.tex");
    presence.cursorPos = 12;
    presence.anchorPos = 8;
    presence.lastSeenMs = 1234567890;
    provider.publishPresence(presence);

    const QVector<Presence> listed = provider.listPresence();
    QCOMPARE(listed.size(), 1);
    QCOMPARE(listed.at(0).userId, QStringLiteral("u1"));
    QCOMPARE(listed.at(0).displayName, QStringLiteral("User One"));
    QCOMPARE(listed.at(0).color.name(), QStringLiteral("#ff8800"));
    QCOMPARE(listed.at(0).filePath, QStringLiteral("/paper/main.tex"));
    QCOMPARE(listed.at(0).cursorPos, 12);
    QCOMPARE(listed.at(0).anchorPos, 8);
    QCOMPARE(listed.at(0).lastSeenMs, 1234567890);

    // snapshot 上传 / 下载
    QVERIFY(provider.uploadSnapshot(QStringLiteral("doc-1"), QStringLiteral("abcX"), seq));
    QString downloaded;
    qint64 snapshotSeq = 0;
    QVERIFY(provider.downloadSnapshot(QStringLiteral("doc-1"), &downloaded, &snapshotSeq));
    QCOMPARE(downloaded, QStringLiteral("abcX"));
    QCOMPARE(snapshotSeq, seq);
}

void TestV4Collab::unreachableServerFailsGracefully() {
    // 选一个未被监听的端口；此测试只校验失败路径不会崩溃/挂起。
    CollaborationConfig config;
    config.serverUrl = QStringLiteral("http://127.0.0.1:1");
    config.timeoutMs = 300;
    HttpCollaborationProvider provider(config);

    QVERIFY(!provider.ping());
    QCOMPARE(provider.submitOperations(QStringLiteral("doc"), {}), 0);
    QVERIFY(provider.fetchOperations(QStringLiteral("doc"), 0).isEmpty());
    QVERIFY(provider.listPresence().isEmpty());
    QString text;
    qint64 seq = -1;
    QVERIFY(!provider.downloadSnapshot(QStringLiteral("doc"), &text, &seq));
}

QTEST_GUILESS_MAIN(TestV4Collab)
#include "test_v4_collab.moc"
