#include "OnlineAdapters.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace PaperStudio::Bib {
namespace {

QJsonValue firstInArray(const QJsonArray& arr) {
    return arr.isEmpty() ? QJsonValue() : arr.at(0);
}

} // namespace

QList<NormalizedRecord> CrossrefAdapter::search(const QString& query, int page, int limit) {
    QMap<QString, QString> params;
    params.insert(QStringLiteral("query"), query);
    params.insert(QStringLiteral("rows"), QString::number(limit));
    params.insert(QStringLiteral("offset"), QString::number((page - 1) * limit));
    params.insert(QStringLiteral("select"), QStringLiteral("DOI,title,author,published,container-title,type,URL"));
    const QJsonObject root = getJson(QStringLiteral("https://api.crossref.org/works"), params);
    QList<NormalizedRecord> out;
    const QJsonArray items = root.value(QStringLiteral("message")).toObject().value(QStringLiteral("items")).toArray();
    for (const QJsonValue& v : items) {
        const QJsonObject item = v.toObject();
        const QString title = firstInArray(item.value(QStringLiteral("title")).toArray()).toString();
        if (title.isEmpty()) continue;
        NormalizedRecord r;
        r.source = name();
        r.title = title;
        for (const QJsonValue& av : item.value(QStringLiteral("author")).toArray()) {
            const QJsonObject a = av.toObject();
            const QString full = (a.value(QStringLiteral("family")).toString() + QStringLiteral(" ")
                                  + a.value(QStringLiteral("given")).toString()).trimmed();
            if (!full.isEmpty()) r.authors << full;
        }
        const QJsonValue parts = firstInArray(item.value(QStringLiteral("published")).toObject()
                                                   .value(QStringLiteral("date-parts")).toArray());
        if (parts.isArray()) r.year = firstInArray(parts.toArray()).toString();
        r.venue = firstInArray(item.value(QStringLiteral("container-title")).toArray()).toString();
        r.doi = item.value(QStringLiteral("DOI")).toString();
        r.url = item.value(QStringLiteral("URL")).toString();
        const QString ctype = item.value(QStringLiteral("type")).toString();
        r.type = (ctype == QStringLiteral("journal-article") || ctype == QStringLiteral("proceedings-article"))
                 ? QStringLiteral("article") : QStringLiteral("misc");
        out << r;
    }
    return out;
}

QList<NormalizedRecord> ArxivAdapter::search(const QString& query, int page, int limit) {
    QMap<QString, QString> params;
    params.insert(QStringLiteral("search_query"), QStringLiteral("all:") + query);
    params.insert(QStringLiteral("start"), QString::number((page - 1) * limit));
    params.insert(QStringLiteral("max_results"), QString::number(limit));
    params.insert(QStringLiteral("sortBy"), QStringLiteral("relevance"));
    const QByteArray xml = get(QStringLiteral("https://export.arxiv.org/api/query"), params);
    QList<NormalizedRecord> out;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement() || reader.name() != QStringLiteral("entry")) continue;
        NormalizedRecord r;
        r.source = name();
        while (!reader.atEnd()) {
            reader.readNext();
            if (reader.isEndElement() && reader.name() == QStringLiteral("entry")) break;
            if (!reader.isStartElement()) continue;
            const QString tag = reader.name().toString();
            if (tag == QStringLiteral("title")) r.title = reader.readElementText().simplified();
            else if (tag == QStringLiteral("published")) r.year = reader.readElementText().left(4);
            else if (tag == QStringLiteral("summary")) r.abstractText = reader.readElementText().simplified();
            else if (tag == QStringLiteral("id")) {
                const QString id = reader.readElementText();
                r.url = id;
                r.sourceId = id.section(QChar('/'), -1);
                // v6.1.0: arXiv 开放 PDF 直链
                if (id.contains(QStringLiteral("/abs/"))) {
                    r.pdfUrl = QStringLiteral("https://arxiv.org/pdf/")
                        + id.section(QStringLiteral("/abs/"), -1) + QStringLiteral(".pdf");
                }
            } else if (tag == QStringLiteral("author")) {
                while (!reader.atEnd()) {
                    reader.readNext();
                    if (reader.isEndElement() && reader.name() == QStringLiteral("author")) break;
                    if (reader.isStartElement() && reader.name() == QStringLiteral("name")) {
                        r.authors << reader.readElementText().trimmed();
                    }
                }
            } else if (tag == QStringLiteral("link")) {
                const QXmlStreamAttributes attrs = reader.attributes();
                if (attrs.value(QStringLiteral("title")).toString() == QStringLiteral("doi")) {
                    r.doi = attrs.value(QStringLiteral("href")).toString();
                }
            } else {
                reader.readNext();
            }
        }
        if (!r.title.isEmpty()) out << r;
    }
    return out;
}

QList<NormalizedRecord> OpenAlexAdapter::search(const QString& query, int page, int limit) {
    QMap<QString, QString> params;
    params.insert(QStringLiteral("search"), query);
    params.insert(QStringLiteral("per-page"), QString::number(limit));
    params.insert(QStringLiteral("page"), QString::number(page));
    const QJsonObject root = getJson(QStringLiteral("https://api.openalex.org/works"), params);
    QList<NormalizedRecord> out;
    for (const QJsonValue& v : root.value(QStringLiteral("results")).toArray()) {
        const QJsonObject item = v.toObject();
        const QString title = item.value(QStringLiteral("title")).toString();
        if (title.isEmpty()) continue;
        NormalizedRecord r;
        r.source = name();
        r.title = title;
        r.sourceId = item.value(QStringLiteral("id")).toString().section(QChar('/'), -1);
        for (const QJsonValue& av : item.value(QStringLiteral("authorships")).toArray()) {
            const QString a = av.toObject().value(QStringLiteral("author")).toObject()
                                 .value(QStringLiteral("display_name")).toString();
            if (!a.isEmpty()) r.authors << a;
        }
        r.year = QString::number(static_cast<int>(item.value(QStringLiteral("publication_year")).toDouble()));
        r.venue = item.value(QStringLiteral("primary_location")).toObject()
                      .value(QStringLiteral("source")).toObject()
                      .value(QStringLiteral("display_name")).toString();
        r.doi = item.value(QStringLiteral("doi")).toString();
        r.doi.remove(QRegularExpression(QStringLiteral("^https?://doi\\.org/")));
        r.url = item.value(QStringLiteral("doi")).toString();
        if (r.url.isEmpty()) r.url = item.value(QStringLiteral("id")).toString();
        out << r;
    }
    return out;
}

QList<NormalizedRecord> PubmedAdapter::search(const QString& query, int page, int limit) {
    const QString base = QStringLiteral("https://eutils.ncbi.nlm.nih.gov/entrez/eutils/");
    QMap<QString, QString> p1;
    p1.insert(QStringLiteral("db"), QStringLiteral("pubmed"));
    p1.insert(QStringLiteral("term"), query);
    p1.insert(QStringLiteral("retmax"), QString::number(limit));
    p1.insert(QStringLiteral("retstart"), QString::number((page - 1) * limit));
    p1.insert(QStringLiteral("retmode"), QStringLiteral("json"));
    const QJsonObject search = getJson(base + QStringLiteral("esearch.fcgi"), p1);
    const QJsonArray ids = search.value(QStringLiteral("esearchresult")).toObject()
                               .value(QStringLiteral("idlist")).toArray();
    if (ids.isEmpty()) return {};
    QStringList idList;
    for (const QJsonValue& v : ids) idList << v.toString();
    QMap<QString, QString> p2;
    p2.insert(QStringLiteral("db"), QStringLiteral("pubmed"));
    p2.insert(QStringLiteral("id"), idList.join(QChar(',')));
    p2.insert(QStringLiteral("retmode"), QStringLiteral("json"));
    const QJsonObject result = getJson(base + QStringLiteral("esummary.fcgi"), p2).value(QStringLiteral("result")).toObject();
    QList<NormalizedRecord> out;
    for (const QString& uid : idList) {
        const QJsonObject item = result.value(uid).toObject();
        const QString title = item.value(QStringLiteral("title")).toString();
        if (title.isEmpty()) continue;
        NormalizedRecord r;
        r.source = name();
        r.sourceId = uid;
        r.title = title;
        for (const QJsonValue& av : item.value(QStringLiteral("authors")).toArray()) {
            const QString a = av.toObject().value(QStringLiteral("name")).toString();
            if (!a.isEmpty()) r.authors << a;
        }
        r.year = item.value(QStringLiteral("pubdate")).toString().left(4);
        r.venue = item.value(QStringLiteral("fulljournalname")).toString();
        for (const QJsonValue& av : item.value(QStringLiteral("articleids")).toArray()) {
            const QJsonObject a = av.toObject();
            if (a.value(QStringLiteral("idtype")).toString() == QStringLiteral("doi")) {
                r.doi = a.value(QStringLiteral("value")).toString();
                break;
            }
        }
        r.url = QStringLiteral("https://pubmed.ncbi.nlm.nih.gov/") + uid + QStringLiteral("/");
        out << r;
    }
    return out;
}

QList<NormalizedRecord> CnkiManualAdapter::search(const QString&, int, int) {
    throw QStringLiteral("知网/万方未提供公开稳定 API；本项目不做爬虫。请用「手动导入 BibTeX/RIS」兜底。");
}

} // namespace PaperStudio::Bib
