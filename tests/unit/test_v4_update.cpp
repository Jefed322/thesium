#include <QtTest>

#include "UpdateChecker.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

using namespace paper::update;

namespace {

/** Minimal HTTP server: serves a manifest JSON and a package byte array. */
class MockHttpServer : public QTcpServer {
public:
    QByteArray manifestBody;
    QByteArray packageBody;

    QString urlFor(const QString& path) const {
        return QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path);
    }

protected:
    void incomingConnection(qintptr handle) override {
        struct ConnState {
            QByteArray buffer;
            bool handled = false;
        };
        auto* socket = new QTcpSocket(this);
        if (!socket->setSocketDescriptor(handle)) {
            delete socket;
            return;
        }
        auto* state = new ConnState();
        connect(socket, &QTcpSocket::readyRead, socket, [this, socket, state]() {
            if (state->handled) return;
            state->buffer.append(socket->readAll());
            const int headerEnd = state->buffer.indexOf("\r\n\r\n");
            if (headerEnd < 0) return;
            state->handled = true;

            QByteArray path = "/";
            const QList<QByteArray> lines = state->buffer.left(headerEnd).split('\r\n');
            if (!lines.isEmpty()) {
                const QList<QByteArray> parts = lines.first().split(' ');
                if (parts.size() >= 2) path = parts.at(1);
            }

            const bool isManifest = path.startsWith("/manifest");
            const bool isPackage = path.startsWith("/package");
            const QByteArray body = isManifest ? manifestBody
                                  : isPackage  ? packageBody
                                               : QByteArray("not found");
            const int status = (isManifest || isPackage) ? 200 : 404;

            QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " OK\r\n";
            response += "Content-Type: application/octet-stream\r\n";
            response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
            response += "Connection: close\r\n\r\n";
            response += body;
            socket->write(response);
            socket->flush();
            socket->disconnectFromHost();
        });
        connect(socket, &QTcpSocket::disconnected, socket, [socket, state]() {
            socket->deleteLater();
            delete state;
        });
    }
};

QByteArray jsonManifest(const QString& version, const QString& sha, qint64 size) {
    const QString json = QStringLiteral(
        "{\"version\":\"%1\",\"channel\":\"stable\","
        "\"releaseDate\":\"2026-11-28T00:00:00Z\","
        "\"downloadUrl\":\"http://127.0.0.1/package.zip\","
        "\"sha256\":\"%2\",\"size\":%3,\"notes\":\"v4 notes\"}")
        .arg(version, sha).arg(size);
    return json.toUtf8();
}

} // namespace

class TestV4Update : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void fromJsonValidAndInvalid();
    void isNewerVersions();
    void checkReadsManifest();
    void downloadVerifiesHash();
    void downloadRejectsWrongHash();
    void verifyFileSha256Matches();
};

void TestV4Update::initTestCase() {
    // Keep the mock server reachable even on machines with a system proxy.
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
}

void TestV4Update::fromJsonValidAndInvalid() {
    const QByteArray valid = jsonManifest(QStringLiteral("4.0.0"),
                                          QStringLiteral("ABCDEF"), 1234);
    QString error;
    const UpdateInfo info = UpdateInfo::fromJson(valid, &error);
    QVERIFY2(info.isValid(), qPrintable(error));
    QCOMPARE(info.version, QStringLiteral("4.0.0"));
    QCOMPARE(info.channel, QStringLiteral("stable"));
    QCOMPARE(info.downloadUrl, QStringLiteral("http://127.0.0.1/package.zip"));
    QCOMPARE(info.sha256, QStringLiteral("abcdef"));
    QCOMPARE(info.size, qint64(1234));
    QCOMPARE(info.notes, QStringLiteral("v4 notes"));

    error.clear();
    QVERIFY(!UpdateInfo::fromJson(QByteArrayLiteral("not json"), &error).isValid());
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!UpdateInfo::fromJson(QByteArrayLiteral("{\"channel\":\"stable\"}"), &error).isValid());
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!UpdateInfo::fromJson(QByteArrayLiteral("[]"), &error).isValid());
}

void TestV4Update::isNewerVersions() {
    QVERIFY(UpdateChecker::isNewer(QStringLiteral("4.0.0"), QStringLiteral("3.0.0")));
    QVERIFY(UpdateChecker::isNewer(QStringLiteral("3.0.1"), QStringLiteral("3.0.0")));
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("3.0.0"), QStringLiteral("3.0.0")));
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("2.9.9"), QStringLiteral("3.0.0")));
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("bad"), QStringLiteral("3.0.0")));
}

void TestV4Update::checkReadsManifest() {
    MockHttpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.manifestBody = jsonManifest(QStringLiteral("4.0.0"),
                                       QStringLiteral("aabbcc"), 2048);

    UpdateChecker checker;
    QString error;
    const UpdateInfo info = checker.check(server.urlFor("/manifest.json"), &error);
    QVERIFY2(info.isValid(), qPrintable(error));
    QCOMPARE(info.version, QStringLiteral("4.0.0"));
    QCOMPARE(info.size, qint64(2048));
    QCOMPARE(info.sha256, QStringLiteral("aabbcc"));
}

void TestV4Update::downloadVerifiesHash() {
    MockHttpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray payload = QByteArrayLiteral("PaperStudio v4 test payload");
    server.packageBody = payload;
    const QString sha = QString::fromLatin1(
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());

    QTemporaryDir cache;
    QVERIFY(cache.isValid());
    UpdateChecker checker(cache.path());
    const DownloadResult result = checker.download(server.urlFor("/package.zip"), sha,
                                                   QStringLiteral("v4.zip"), payload.size());
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(QFile::exists(result.filePath));
    QCOMPARE(QFileInfo(result.filePath).size(), qint64(payload.size()));
    QCOMPARE(UpdateChecker::verifyFileSha256(result.filePath), sha);
}

void TestV4Update::downloadRejectsWrongHash() {
    MockHttpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    server.packageBody = QByteArrayLiteral("PaperStudio v4 test payload");

    QTemporaryDir cache;
    QVERIFY(cache.isValid());
    UpdateChecker checker(cache.path());
    const DownloadResult result = checker.download(
        server.urlFor("/package.zip"), QStringLiteral("0000000000000000"),
        QStringLiteral("bad.zip"));
    QVERIFY(!result.ok);
    QVERIFY(!result.error.isEmpty());
    QVERIFY(!QFile::exists(cache.filePath("bad.zip")));
}

void TestV4Update::verifyFileSha256Matches() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray data = QByteArrayLiteral("checksum test content");
    const QString path = dir.filePath("blob.bin");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), qint64(data.size()));
    file.close();

    const QString expected = QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
    QCOMPARE(UpdateChecker::verifyFileSha256(path), expected);
    QVERIFY(UpdateChecker::verifyFileSha256(dir.filePath("missing.bin")).isEmpty());
}

QTEST_MAIN(TestV4Update)
#include "test_v4_update.moc"
