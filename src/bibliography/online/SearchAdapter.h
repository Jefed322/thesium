#pragma once

#include "../BibEntry.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

/** 在线检索归一化记录（各源适配器 → 统一模型）。 */
struct NormalizedRecord {
    QString source;
    QString sourceId;
    QString title;
    QStringList authors;
    QString year;
    QString venue;
    QString doi;
    QString url;
    QString pdfUrl;          // v6.1.0: 开放源返回的 PDF 直链（可能为空）
    QString abstractText;
    QString type = QStringLiteral("article");

    QString fingerprint() const;
    BibEntry toBibEntry(const QString& key) const;
    QJsonObject toJson() const;
    static NormalizedRecord fromJson(const QJsonObject& obj);
};

/** 简单节流器：按主机最小请求间隔（毫秒）。 */
class RateLimiter {
public:
    explicit RateLimiter(int minIntervalMs = 1000) : m_interval(minIntervalMs) {}
    void wait(const QString& url);
private:
    int m_interval;
    QMap<QString, qint64> m_last;
};

/** 统一检索接口。 */
class SearchAdapter {
public:
    virtual ~SearchAdapter() = default;
    QString name() const { return m_name; }
    virtual QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) = 0;
protected:
    explicit SearchAdapter(QString name, int minIntervalMs = 1000)
        : m_name(std::move(name)), m_limiter(minIntervalMs) {}
    QByteArray get(const QString& url, const QMap<QString, QString>& params);
    QJsonObject getJson(const QString& url, const QMap<QString, QString>& params);
    QString m_name;
    RateLimiter m_limiter;
    int m_timeoutMs = 20000;
};

struct AggregatedResult {
    QList<NormalizedRecord> records;
    QMap<QString, QString> errors;
};

/** 聚合搜索：限流 + 文件缓存 + 跨源去重。 */
class AggregatedSearch {
public:
    AggregatedSearch(QList<SearchAdapter*> adapters, QString cachePath, int ttlSeconds = 3600,
                     int perSource = 5);
    AggregatedResult search(const QString& query, const QStringList& sources = {});

private:
    QList<SearchAdapter*> m_adapters;
    QString m_cachePath;
    int m_ttl;
    int m_perSource;
};

} // namespace PaperStudio::Bib
