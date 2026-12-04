#include "SearchAdapter.h"

#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

namespace PaperStudio::Bib {

QString NormalizedRecord::fingerprint() const {
    const QString d = doiNormalized(doi);
    return d.isEmpty() ? QStringLiteral("title:") + titleFingerprint(title, year)
                       : QStringLiteral("doi:") + d;
}

BibEntry NormalizedRecord::toBibEntry(const QString& key) const {
    BibEntry e;
    e.type = type;
    e.key = key;
    e.source = source;
    e.uid = sourceId;
    e.fields.insert(QStringLiteral("type"), type);
    e.fields.insert(QStringLiteral("key"), key);
    if (!title.isEmpty()) e.fields.insert(QStringLiteral("title"), title);
    if (!authors.isEmpty()) e.fields.insert(QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
    if (!year.isEmpty()) e.fields.insert(QStringLiteral("year"), year);
    if (!doi.isEmpty()) e.fields.insert(QStringLiteral("doi"), doi);
    if (!url.isEmpty()) e.fields.insert(QStringLiteral("url"), url);
    if (!pdfUrl.isEmpty()) e.fields.insert(QStringLiteral("pdfurl"), pdfUrl);
    if (!venue.isEmpty()) {
        e.fields.insert(type == QStringLiteral("article") ? QStringLiteral("journal")
                                                          : QStringLiteral("booktitle"), venue);
    }
    if (!abstractText.isEmpty()) e.fields.insert(QStringLiteral("abstract"), abstractText);
    return e;
}

QJsonObject NormalizedRecord::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("source"), source);
    obj.insert(QStringLiteral("sourceId"), sourceId);
    obj.insert(QStringLiteral("title"), title);
    QJsonArray authorsArr;
    for (const QString& a : authors) authorsArr.append(a);
    obj.insert(QStringLiteral("authors"), authorsArr);
    obj.insert(QStringLiteral("year"), year);
    obj.insert(QStringLiteral("venue"), venue);
    obj.insert(QStringLiteral("doi"), doi);
    obj.insert(QStringLiteral("url"), url);
    obj.insert(QStringLiteral("pdfUrl"), pdfUrl);
    obj.insert(QStringLiteral("abstractText"), abstractText);
    obj.insert(QStringLiteral("type"), type);
    return obj;
}

NormalizedRecord NormalizedRecord::fromJson(const QJsonObject& obj) {
    NormalizedRecord r;
    r.source = obj.value(QStringLiteral("source")).toString();
    r.sourceId = obj.value(QStringLiteral("sourceId")).toString();
    r.title = obj.value(QStringLiteral("title")).toString();
    for (const QJsonValue& v : obj.value(QStringLiteral("authors")).toArray()) r.authors << v.toString();
    r.year = obj.value(QStringLiteral("year")).toString();
    r.venue = obj.value(QStringLiteral("venue")).toString();
    r.doi = obj.value(QStringLiteral("doi")).toString();
    r.url = obj.value(QStringLiteral("url")).toString();
    r.pdfUrl = obj.value(QStringLiteral("pdfUrl")).toString();
    r.abstractText = obj.value(QStringLiteral("abstractText")).toString();
    r.type = obj.value(QStringLiteral("type")).toString(QStringLiteral("article"));
    return r;
}

void RateLimiter::wait(const QString& url) {
    const QString host = QUrl(url).host();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 last = m_last.value(host, 0);
    if (now - last < m_interval) QThread::msleep(static_cast<unsigned long>(m_interval - (now - last)));
    m_last.insert(host, QDateTime::currentMSecsSinceEpoch());
}

QByteArray SearchAdapter::get(const QString& url, const QMap<QString, QString>& params) {
    m_limiter.wait(url);
    QUrlQuery query;
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) query.addQueryItem(it.key(), it.value());
    QUrl full(url);
    full.setQuery(query);
    QNetworkAccessManager manager;
    QNetworkRequest request(full);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("PaperStudio-S3/0.1 (academic editor research)"));
    QNetworkReply* reply = manager.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(m_timeoutMs);
    loop.exec();
    if (!reply->isFinished()) {
        reply->abort();
        throw QStringLiteral("请求超时：") + url;
    }
    if (reply->error() != QNetworkReply::NoError) {
        const QString err = reply->errorString();
        reply->deleteLater();
        throw err;
    }
    const QByteArray data = reply->readAll();
    reply->deleteLater();
    return data;
}

QJsonObject SearchAdapter::getJson(const QString& url, const QMap<QString, QString>& params) {
    const QByteArray data = get(url, params);
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError) throw QStringLiteral("JSON 解析失败：") + err.errorString();
    return doc.object();
}

AggregatedSearch::AggregatedSearch(QList<SearchAdapter*> adapters, QString cachePath, int ttlSeconds, int perSource)
    : m_adapters(std::move(adapters)), m_cachePath(std::move(cachePath)),
      m_ttl(ttlSeconds), m_perSource(perSource) {}

AggregatedResult AggregatedSearch::search(const QString& query, const QStringList& sources) {
    AggregatedResult result;
    QSet<QString> seen;
    QJsonObject cache;
    QFile f(m_cachePath);
    if (!m_cachePath.isEmpty() && f.open(QIODevice::ReadOnly)) {
        cache = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
    }
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    for (SearchAdapter* adapter : m_adapters) {
        if (!adapter || (!sources.isEmpty() && !sources.contains(adapter->name()))) continue;
        const QString key = adapter->name() + QStringLiteral("|") + query.toLower();
        QList<NormalizedRecord> records;
        const QJsonValue cached = cache.value(key);
        const qint64 ts = static_cast<qint64>(cached.toObject().value(QStringLiteral("ts")).toDouble());
        if (cached.isObject() && now - ts <= m_ttl) {
            for (const QJsonValue& v : cached.toObject().value(QStringLiteral("value")).toArray()) {
                records << NormalizedRecord::fromJson(v.toObject());
            }
        } else {
            try {
                records = adapter->search(query, 1, m_perSource);
                QJsonArray arr;
                for (const NormalizedRecord& r : records) arr.append(r.toJson());
                QJsonObject entry;
                entry.insert(QStringLiteral("ts"), now);
                entry.insert(QStringLiteral("value"), arr);
                cache.insert(key, entry);
                if (!m_cachePath.isEmpty()) {
                    QFile out(m_cachePath);
                    QFileInfo(m_cachePath).absoluteDir().mkpath(QStringLiteral("."));
                    if (out.open(QIODevice::WriteOnly)) {
                        out.write(QJsonDocument(cache).toJson());
                        out.close();
                    }
                }
            } catch (const QString& err) {
                result.errors.insert(adapter->name(), err);
                continue;
            }
        }
        for (int i = 0; i < qMin(m_perSource, records.size()); ++i) {
            const NormalizedRecord& r = records.at(i);
            if (seen.contains(r.fingerprint())) continue;
            seen.insert(r.fingerprint());
            result.records << r;
        }
    }
    return result;
}

} // namespace PaperStudio::Bib
