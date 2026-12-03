#include <QtTest>

#include <QCryptographicHash>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QUrl>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>

#include "HttpSyncSupport.h"
#include "S3SyncProvider.h"
#include "WebDAVSyncProvider.h"

using namespace paper::sync;

namespace {

/** 用 ETag 的 MD5 生成一个稳定的版本标识，便于断言修订号变化。 */
QByteArray etagFor(const QByteArray& content) {
    return QByteArrayLiteral("\"") +
           QCryptographicHash::hash(content, QCryptographicHash::Md5).toHex() +
           QByteArrayLiteral("\"");
}

const char* kLastModified = "Wed, 21 Oct 2015 07:28:00 GMT";

/** 极简 HTTP 服务：单线程、每个请求一个连接，处理完即关闭。 */
class MockHttpServer : public QTcpServer {
public:
    struct Request {
        QString method;
        QString path;   // 原始请求目标，含 query
        QMap<QString, QString> headers;  // 头名统一小写
        QByteArray body;
    };
    struct Response {
        int status = 200;
        QString reason = QStringLiteral("OK");
        QMap<QString, QString> headers;
        QByteArray body;
    };

    MockHttpServer() {
        connect(this, &QTcpServer::newConnection, this, [this]() {
            while (hasPendingConnections()) {
                QTcpSocket* socket = nextPendingConnection();
                connect(socket, &QTcpSocket::readyRead, this,
                        [this, socket]() { onReadyRead(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    std::function<Response(const Request&)> handler;
    QVector<Request> requests;

private:
    void onReadyRead(QTcpSocket* socket) {
        QByteArray& buffer = buffers[socket];
        buffer.append(socket->readAll());
        while (true) {
            const int headerEnd = buffer.indexOf("\r\n\r\n");
            if (headerEnd < 0) break;
            const QByteArray head = buffer.left(headerEnd);
            const QList<QByteArray> lines = head.split('\n');
            if (lines.isEmpty() || lines.first().trimmed().split(' ').size() < 2) {
                buffer.clear();
                break;
            }
            const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
            Request req;
            req.method = QString::fromLatin1(requestLine.at(0));
            req.path = QString::fromLatin1(requestLine.at(1));
            for (int i = 1; i < lines.size(); ++i) {
                const QByteArray line = lines.at(i).trimmed();
                const int colon = line.indexOf(':');
                if (colon <= 0) continue;
                const QString key = QString::fromLatin1(line.left(colon).trimmed()).toLower();
                req.headers.insert(key, QString::fromLatin1(line.mid(colon + 1).trimmed()));
            }
            const int contentLength =
                req.headers.value(QStringLiteral("content-length"), QStringLiteral("0")).toInt();
            const int bodyStart = headerEnd + 4;
            if (buffer.size() < bodyStart + contentLength) break;  // 等待后续分片
            req.body = buffer.mid(bodyStart, contentLength);
            buffer.remove(0, bodyStart + contentLength);

            requests.append(req);
            const Response resp = handler ? handler(req) : Response{};
            writeResponse(socket, resp);
        }
    }

    void writeResponse(QTcpSocket* socket, const Response& resp) {
        QByteArray data = QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(resp.status) +
                          QByteArrayLiteral(" ") + resp.reason.toLatin1() +
                          QByteArrayLiteral("\r\n");
        for (auto it = resp.headers.constBegin(); it != resp.headers.constEnd(); ++it) {
            data += it.key().toLatin1() + QByteArrayLiteral(": ") + it.value().toLatin1() +
                    QByteArrayLiteral("\r\n");
        }
        data += QByteArrayLiteral("Content-Length: ") + QByteArray::number(resp.body.size()) +
                QByteArrayLiteral("\r\n");
        data += QByteArrayLiteral("Connection: close\r\n\r\n");
        data += resp.body;
        socket->write(data);
        socket->flush();
        socket->disconnectFromHost();
    }

    QHash<QTcpSocket*, QByteArray> buffers;
};

/** 生成 WebDAV 多状态响应：包含根集合，以及按条件筛选的文件条目。 */
QByteArray makeWebDavXml(const QMap<QString, QByteArray>& store, const QString& rootPath,
                         const QString& singleKey = QString(), bool withFiles = true) {
    QString xml = QStringLiteral("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                                 "<d:multistatus xmlns:d=\"DAV:\">\n"
                                 "<d:response><d:href>") +
                  rootPath + QStringLiteral("/</d:href><d:propstat><d:prop>"
                                            "<d:resourcetype><d:collection/></d:resourcetype>"
                                            "</d:prop><d:status>HTTP/1.1 200 OK</d:status>"
                                            "</d:propstat></d:response>\n");
    if (withFiles) {
        for (auto it = store.constBegin(); it != store.constEnd(); ++it) {
            if (!singleKey.isEmpty() && it.key() != singleKey) continue;
            xml += QStringLiteral("<d:response><d:href>") + rootPath + QLatin1Char('/') + it.key() +
                   QStringLiteral("</d:href><d:propstat><d:prop><d:resourcetype/>"
                                  "<d:getetag>") +
                   QString::fromLatin1(etagFor(it.value())) +
                   QStringLiteral("</d:getetag><d:getlastmodified>") +
                   QString::fromLatin1(kLastModified) +
                   QStringLiteral("</d:getlastmodified><d:getcontentlength>") +
                   QString::number(it.value().size()) +
                   QStringLiteral("</d:getcontentlength></d:prop>"
                                  "<d:status>HTTP/1.1 200 OK</d:status></d:propstat>"
                                  "</d:response>\n");
        }
    }
    xml += QStringLiteral("</d:multistatus>\n");
    return xml.toUtf8();
}

void installWebDavHandler(MockHttpServer& server, QMap<QString, QByteArray>& store,
                          const QString& rootPath) {
    const QString prefix = rootPath + QLatin1Char('/');
    server.handler = [&store, rootPath, prefix](const MockHttpServer::Request& req) {
        MockHttpServer::Response resp;
        const QString path = QUrl::fromPercentEncoding(req.path.toUtf8());
        QString rel;
        if (path == rootPath || path == rootPath + QLatin1Char('/')) {
            rel.clear();
        } else if (path.startsWith(prefix)) {
            rel = path.mid(prefix.size());
        } else {
            resp.status = 404;
            resp.reason = QStringLiteral("Not Found");
            return resp;
        }

        if (req.method == QStringLiteral("PROPFIND")) {
            const QString depth = req.headers.value(QStringLiteral("depth"),
                                                    QStringLiteral("infinity"));
            resp.status = 207;
            resp.reason = QStringLiteral("Multi-Status");
            if (depth == QStringLiteral("0")) {
                resp.body = rel.isEmpty()
                                ? makeWebDavXml(store, rootPath, QString(), false)
                                : makeWebDavXml(store, rootPath, rel, true);
            } else {
                resp.body = makeWebDavXml(store, rootPath, QString(), true);
            }
            return resp;
        }
        if (req.method == QStringLiteral("GET") || req.method == QStringLiteral("HEAD")) {
            if (rel.isEmpty() || !store.contains(rel)) {
                resp.status = 404;
                resp.reason = QStringLiteral("Not Found");
            } else {
                resp.status = 200;
                resp.headers.insert(QStringLiteral("ETag"),
                                    QString::fromLatin1(etagFor(store.value(rel))));
                resp.headers.insert(QStringLiteral("Last-Modified"),
                                    QString::fromLatin1(kLastModified));
                if (req.method == QStringLiteral("GET")) resp.body = store.value(rel);
            }
            return resp;
        }
        if (req.method == QStringLiteral("PUT")) {
            const QString ifMatch = req.headers.value(QStringLiteral("if-match"));
            if (!ifMatch.isEmpty() && store.contains(rel) &&
                ifMatch != QString::fromLatin1(etagFor(store.value(rel)))) {
                resp.status = 412;
                resp.reason = QStringLiteral("Precondition Failed");
                return resp;
            }
            store[rel] = req.body;
            resp.status = 201;
            resp.reason = QStringLiteral("Created");
            return resp;
        }
        if (req.method == QStringLiteral("DELETE")) {
            store.remove(rel);
            resp.status = 204;
            resp.reason = QStringLiteral("No Content");
            return resp;
        }
        resp.status = 405;
        resp.reason = QStringLiteral("Method Not Allowed");
        return resp;
    };
}

void installS3Handler(MockHttpServer& server, QMap<QString, QByteArray>& store) {
    const QString s3Prefix = QStringLiteral("PaperStudio/");
    server.handler = [&store, s3Prefix](const MockHttpServer::Request& req) {
        MockHttpServer::Response resp;
        const QString decodedPath = QUrl(QStringLiteral("http://localhost") + req.path)
                                        .path(QUrl::FullyDecoded);
        const QString bucketPrefix = QStringLiteral("/testbucket/");
        if (decodedPath == QStringLiteral("/testbucket") ||
            decodedPath == QStringLiteral("/testbucket/")) {
            // 列表请求
            QString xml = QStringLiteral("<ListBucketResult "
                                         "xmlns=\"http://s3.amazonaws.com/doc/2006-03-01/\">"
                                         "<Name>testbucket</Name><IsTruncated>false</IsTruncated>");
            for (auto it = store.constBegin(); it != store.constEnd(); ++it) {
                xml += QStringLiteral("<Contents><Key>") + s3Prefix + it.key() +
                       QStringLiteral("</Key><ETag>") +
                       QString::fromLatin1(etagFor(it.value())) +
                       QStringLiteral("</ETag><LastModified>") +
                       QString::fromLatin1(kLastModified) +
                       QStringLiteral("</LastModified><Size>") +
                       QString::number(it.value().size()) +
                       QStringLiteral("</Size></Contents>");
            }
            xml += QStringLiteral("</ListBucketResult>");
            resp.status = 200;
            resp.body = xml.toUtf8();
            return resp;
        }
        if (!decodedPath.startsWith(bucketPrefix)) {
            resp.status = 404;
            resp.reason = QStringLiteral("Not Found");
            return resp;
        }
        const QString fullKey = decodedPath.mid(bucketPrefix.size());
        const QString rel = fullKey.startsWith(s3Prefix) ? fullKey.mid(s3Prefix.size()) : fullKey;

        if (req.method == QStringLiteral("GET") || req.method == QStringLiteral("HEAD")) {
            if (!store.contains(rel)) {
                resp.status = 404;
                resp.reason = QStringLiteral("Not Found");
            } else {
                resp.status = 200;
                resp.headers.insert(QStringLiteral("ETag"),
                                    QString::fromLatin1(etagFor(store.value(rel))));
                resp.headers.insert(QStringLiteral("Last-Modified"),
                                    QString::fromLatin1(kLastModified));
                if (req.method == QStringLiteral("GET")) resp.body = store.value(rel);
            }
            return resp;
        }
        if (req.method == QStringLiteral("PUT")) {
            const QString ifMatch = req.headers.value(QStringLiteral("if-match"));
            if (!ifMatch.isEmpty() && store.contains(rel) &&
                ifMatch != QString::fromLatin1(etagFor(store.value(rel)))) {
                resp.status = 412;
                resp.reason = QStringLiteral("Precondition Failed");
                return resp;
            }
            store[rel] = req.body;
            resp.status = 200;
            return resp;
        }
        if (req.method == QStringLiteral("DELETE")) {
            store.remove(rel);
            resp.status = 204;
            resp.reason = QStringLiteral("No Content");
            return resp;
        }
        resp.status = 405;
        resp.reason = QStringLiteral("Method Not Allowed");
        return resp;
    };
}

} // namespace

class TestV4Sync : public QObject {
    Q_OBJECT

private slots:
    void webdavCrud();
    void webdavConflict();
    void webdavBearerAuth();
    void s3CrudAndList();
    void s3SignatureHeaders();
    void revisionFromEtagStability();
};

void TestV4Sync::webdavCrud() {
    MockHttpServer server;
    QMap<QString, QByteArray> store;
    installWebDavHandler(server, store, QStringLiteral("/dav/PaperStudio"));
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WebDAVConfig config;
    config.url = QStringLiteral("http://127.0.0.1:%1/dav/PaperStudio").arg(server.serverPort());
    config.username = QStringLiteral("user");
    config.password = QStringLiteral("pass");
    WebDAVSyncProvider provider(config);

    QCOMPARE(provider.name(), QStringLiteral("WebDAV"));
    QVERIFY(provider.ping());

    const SyncResult pushed = provider.put(QStringLiteral("thesis/main.tex"), "hello");
    QVERIFY2(pushed.ok, qPrintable(pushed.message));
    QVERIFY(provider.has(QStringLiteral("thesis/main.tex")));

    const RemoteFile fetched = provider.fetch(QStringLiteral("thesis/main.tex"));
    QCOMPARE(fetched.path, QStringLiteral("thesis/main.tex"));
    QCOMPARE(fetched.content, QByteArray("hello"));
    QVERIFY(fetched.modifiedMs > 0);
    QVERIFY(fetched.revision != 0);

    const QVector<RemoteFile> files = provider.list();
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.first().path, QStringLiteral("thesis/main.tex"));
    QCOMPARE(files.first().content, QByteArray("hello"));
    QCOMPARE(files.first().revision, fetched.revision);

    const SyncResult updated = provider.put(QStringLiteral("thesis/main.tex"), "hello world",
                                            fetched.revision);
    QVERIFY2(updated.ok, qPrintable(updated.message));
    QCOMPARE(provider.fetch(QStringLiteral("thesis/main.tex")).content,
             QByteArray("hello world"));

    QVERIFY(provider.remove(QStringLiteral("thesis/main.tex")));
    QVERIFY(!provider.has(QStringLiteral("thesis/main.tex")));
    QVERIFY(provider.fetch(QStringLiteral("thesis/main.tex")).path.isEmpty());
}

void TestV4Sync::webdavConflict() {
    MockHttpServer server;
    QMap<QString, QByteArray> store;
    installWebDavHandler(server, store, QStringLiteral("/dav/PaperStudio"));
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WebDAVConfig config;
    config.url = QStringLiteral("http://127.0.0.1:%1/dav/PaperStudio").arg(server.serverPort());
    WebDAVSyncProvider provider(config);

    QVERIFY(provider.put(QStringLiteral("a.tex"), "v1").ok);
    const qint64 revision = provider.fetch(QStringLiteral("a.tex")).revision;
    QVERIFY(revision >= 0);

    // 模拟别的客户端改了远端内容，本地手里是旧修订号
    store[QStringLiteral("a.tex")] = "v2";

    const SyncResult conflict = provider.put(QStringLiteral("a.tex"), "v3", revision);
    QVERIFY(!conflict.ok);
    QVERIFY2(conflict.message.contains(QStringLiteral("conflict")),
             qPrintable(conflict.message));
    QCOMPARE(store.value(QStringLiteral("a.tex")), QByteArray("v2"));
}

void TestV4Sync::webdavBearerAuth() {
    MockHttpServer server;
    QMap<QString, QByteArray> store;
    installWebDavHandler(server, store, QStringLiteral("/dav/PaperStudio"));
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    WebDAVConfig config;
    config.url = QStringLiteral("http://127.0.0.1:%1/dav/PaperStudio").arg(server.serverPort());
    config.username = QStringLiteral("user");
    config.password = QStringLiteral("pass");
    config.bearerToken = QStringLiteral("token-abc");
    WebDAVSyncProvider provider(config);

    QVERIFY(provider.ping());
    QVERIFY(!server.requests.isEmpty());
    const QString auth = server.requests.first().headers.value(QStringLiteral("authorization"));
    QVERIFY2(auth.startsWith(QStringLiteral("Bearer token-abc")), qPrintable(auth));
}

void TestV4Sync::s3CrudAndList() {
    MockHttpServer server;
    QMap<QString, QByteArray> store;
    installS3Handler(server, store);
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    S3Config config;
    config.endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    config.region = QStringLiteral("us-east-1");
    config.bucket = QStringLiteral("testbucket");
    config.accessKey = QStringLiteral("AKIDEXAMPLE");
    config.secretKey = QStringLiteral("wJalrXUtnFEMI/K7MDENG+bPxRfiCYEXAMPLEKEY");
    config.prefix = QStringLiteral("PaperStudio/");
    config.usePathStyle = true;
    S3SyncProvider provider(config);

    QCOMPARE(provider.name(), QStringLiteral("S3"));
    QVERIFY(provider.ping());

    const SyncResult pushed = provider.put(QStringLiteral("notes.tex"), "S3 content");
    QVERIFY2(pushed.ok, qPrintable(pushed.message));
    QVERIFY(provider.has(QStringLiteral("notes.tex")));

    const RemoteFile fetched = provider.fetch(QStringLiteral("notes.tex"));
    QCOMPARE(fetched.path, QStringLiteral("notes.tex"));
    QCOMPARE(fetched.content, QByteArray("S3 content"));
    QVERIFY(fetched.revision != 0);

    const QVector<RemoteFile> files = provider.list();
    QCOMPARE(files.size(), 1);
    QCOMPARE(files.first().path, QStringLiteral("notes.tex"));
    QCOMPARE(files.first().content, QByteArray("S3 content"));
    QCOMPARE(files.first().revision, fetched.revision);

    QVERIFY(provider.remove(QStringLiteral("notes.tex")));
    QVERIFY(!provider.has(QStringLiteral("notes.tex")));
    QVERIFY(provider.list().isEmpty());
}

void TestV4Sync::s3SignatureHeaders() {
    MockHttpServer server;
    QMap<QString, QByteArray> store;
    installS3Handler(server, store);
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    S3Config config;
    config.endpoint = QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    config.region = QStringLiteral("us-east-1");
    config.bucket = QStringLiteral("testbucket");
    config.accessKey = QStringLiteral("AKIDEXAMPLE");
    config.secretKey = QStringLiteral("wJalrXUtnFEMI/K7MDENG+bPxRfiCYEXAMPLEKEY");
    S3SyncProvider provider(config);

    const QByteArray payload = "signed payload";
    QVERIFY(provider.put(QStringLiteral("sig.tex"), payload).ok);
    QCOMPARE(provider.fetch(QStringLiteral("sig.tex")).content, payload);

    const MockHttpServer::Request* putRequest = nullptr;
    const MockHttpServer::Request* getRequest = nullptr;
    for (const MockHttpServer::Request& request : server.requests) {
        if (request.method == QStringLiteral("PUT") && !putRequest) putRequest = &request;
        if (request.method == QStringLiteral("GET") && !getRequest) getRequest = &request;
    }
    QVERIFY(putRequest != nullptr);
    QVERIFY(getRequest != nullptr);

    const QString authorization = putRequest->headers.value(QStringLiteral("authorization"));
    QVERIFY2(authorization.startsWith(QStringLiteral("AWS4-HMAC-SHA256 ")),
             qPrintable(authorization));
    QVERIFY(authorization.contains(QStringLiteral("Credential=AKIDEXAMPLE/")));
    QVERIFY(authorization.contains(QStringLiteral("/us-east-1/s3/aws4_request,")));
    QVERIFY(authorization.contains(QStringLiteral("SignedHeaders=host;x-amz-content-sha256;x-amz-date")));
    QVERIFY(authorization.contains(QStringLiteral("Signature=")));
    QVERIFY(!putRequest->headers.value(QStringLiteral("x-amz-date")).isEmpty());

    const QByteArray payloadHash =
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex();
    QCOMPARE(putRequest->headers.value(QStringLiteral("x-amz-content-sha256")),
             QString::fromLatin1(payloadHash));

    const QByteArray emptyHash =
        QCryptographicHash::hash(QByteArray(), QCryptographicHash::Sha256).toHex();
    QCOMPARE(getRequest->headers.value(QStringLiteral("x-amz-content-sha256")),
             QString::fromLatin1(emptyHash));
}

void TestV4Sync::revisionFromEtagStability() {
    const QString etag = QStringLiteral("\"abc123\"");
    QCOMPARE(revisionFromEtag(etag), revisionFromEtag(etag));
    QCOMPARE(revisionFromEtag(QStringLiteral("W/\"abc123\"")), revisionFromEtag(etag));
    QVERIFY(revisionFromEtag(etag) != revisionFromEtag(QStringLiteral("\"def456\"")));
}

QTEST_MAIN(TestV4Sync)
#include "test_v4_sync.moc"
