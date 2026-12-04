#include "FullTextLocator.h"

#include "online/OnlineAdapters.h"

#include <QUrl>

namespace PaperStudio::Bib {

FullTextLocator::FullTextLocator(QString cachePath, int ttlSeconds)
    : m_cachePath(std::move(cachePath)), m_ttl(ttlSeconds) {}

QList<FullTextCandidate> FullTextLocator::find(const BibEntry& entry,
                                               const QStringList& sources) {
    QList<FullTextCandidate> out;

    // 已有本地 PDF：直接作为第一个候选
    if (!entry.pdfPath.isEmpty()) {
        FullTextCandidate local;
        local.url = QUrl::fromLocalFile(entry.pdfPath).toString();
        local.source = QStringLiteral("本地附件");
        local.licenseNote = QStringLiteral("已关联的本地 PDF");
        out << local;
    }

    // 用题名 + DOI 查询开放源，取返回的 pdfUrl 字段
    QString query = entry.title();
    if (!entry.doi().isEmpty()) query = entry.doi();
    if (query.isEmpty()) return out;

    QList<SearchAdapter*> adapters;
    ArxivAdapter arxiv;
    PubmedAdapter pubmed;
    CrossrefAdapter crossref;
    OpenAlexAdapter openalex;
    const QStringList enabled = sources.isEmpty()
        ? QStringList{QStringLiteral("arxiv"), QStringLiteral("pubmed"),
                      QStringLiteral("crossref"), QStringLiteral("openalex")}
        : sources;
    if (enabled.contains(QStringLiteral("arxiv"))) adapters << &arxiv;
    if (enabled.contains(QStringLiteral("pubmed"))) adapters << &pubmed;
    if (enabled.contains(QStringLiteral("crossref"))) adapters << &crossref;
    if (enabled.contains(QStringLiteral("openalex"))) adapters << &openalex;

    AggregatedSearch search(adapters, m_cachePath, m_ttl, 5);
    const auto result = search.search(query);
    for (const auto& record : result.records) {
        if (record.pdfUrl.isEmpty()) continue;
        FullTextCandidate c;
        c.url = record.pdfUrl;
        c.source = record.source;
        c.licenseNote = QStringLiteral("开放源提供的 PDF 链接；请遵守来源站点的使用条款");
        out << c;
    }

    // 按 url 去重（避免依赖 operator==）
    QList<FullTextCandidate> unique;
    QList<QString> seen;
    for (const auto& c : out) {
        if (!seen.contains(c.url)) {
            seen << c.url;
            unique << c;
        }
    }
    return unique;
}

} // namespace PaperStudio::Bib
