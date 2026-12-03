#include "HttpSyncSupport.h"

#include <QEventLoop>
#include <QCryptographicHash>
#include <QLocale>
#include <QNetworkReply>
#include <QSslError>
#include <QTimer>
#include <QTimeZone>
#include <QUrl>

namespace paper::sync {

HttpReply httpSend(QNetworkAccessManager* nam, QNetworkRequest request,
                   const QByteArray& verb, const QByteArray& body,
                   int timeoutMs, bool ignoreSslErrors) {
    HttpReply result;
    if (!nam) {
        result.error = QStringLiteral("网络管理器为空");
        return result;
    }

    QNetworkReply* reply = nullptr;
    const QByteArray method = verb.trimmed().toUpper();
    if (method == "GET") {
        reply = nam->get(request);
    } else if (method == "PUT") {
        reply = nam->put(request, body);
    } else if (method == "POST") {
        reply = nam->post(request, body);
    } else if (method == "HEAD") {
        reply = nam->head(request);
    } else if (method == "DELETE") {
        reply = nam->deleteResource(request);
    } else {
        reply = nam->sendCustomRequest(request, method, body);
    }
    if (!reply) {
        result.error = QStringLiteral("无法创建网络请求");
        return result;
    }

    if (ignoreSslErrors) {
        QObject::connect(reply, &QNetworkReply::sslErrors, reply,
                         [](const QList<QSslError>&) {});
    }

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(qMax(100, timeoutMs));
    loop.exec();
    timer.stop();

    result.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    result.body = reply->readAll();
    const auto pairs = reply->rawHeaderPairs();
    for (const auto& pair : pairs) {
        result.headers.insert(pair.first.toLower(), pair.second);
    }
    if (reply->error() != QNetworkReply::NoError) {
        result.error = reply->errorString();
    }
    reply->deleteLater();
    return result;
}

QString normalizeRemotePath(const QString& path) {
    QString p = path.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1Char('/'))) p.remove(0, 1);
    if (p.contains(QLatin1Char(':'))) return {};

    QStringList safe;
    for (const QString& part : p.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (part == QStringLiteral("..")) return {};
        if (part == QStringLiteral(".")) continue;
        safe << part;
    }
    return safe.join(QLatin1Char('/'));
}

QString encodeRemotePath(const QString& path) {
    const QString normalized = normalizeRemotePath(path);
    if (normalized.isEmpty()) return {};
    const QStringList segments = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList encoded;
    for (const QString& segment : segments) {
        encoded << QString::fromUtf8(QUrl::toPercentEncoding(segment.toUtf8()));
    }
    return encoded.join(QLatin1Char('/'));
}

qint64 revisionFromEtag(const QString& etag) {
    QString value = etag.trimmed();
    if (value.startsWith(QStringLiteral("W/"), Qt::CaseInsensitive)) value.remove(0, 2);
    if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"'))) {
        value = value.mid(1, value.size() - 2);
    }
    const QByteArray digest = QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Md5);
    quint64 number = 0;
    for (int i = 0; i < 8 && i < digest.size(); ++i) {
        number = (number << 8) | static_cast<unsigned char>(digest.at(i));
    }
    return static_cast<qint64>(number & 0x7fffffffffffffffULL);
}

qint64 parseHttpDate(const QString& value) {
    if (value.isEmpty()) return 0;
    QDateTime dt = QDateTime::fromString(value, Qt::RFC2822Date);
    if (!dt.isValid()) {
        dt = QLocale::c().toDateTime(value,
                                     QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"));
    }
    if (!dt.isValid()) dt = QDateTime::fromString(value, Qt::ISODate);
    if (!dt.isValid()) return 0;
    if (dt.timeSpec() == Qt::LocalTime) dt.setTimeZone(QTimeZone::UTC);
    return dt.toMSecsSinceEpoch();
}

QByteArray basicAuthValue(const QString& user, const QString& password) {
    const QByteArray token = (user + QLatin1Char(':') + password).toUtf8();
    return "Basic " + token.toBase64();
}

} // namespace paper::sync
