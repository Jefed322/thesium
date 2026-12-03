#pragma once

#include "SearchAdapter.h"

namespace PaperStudio::Bib {

class CrossrefAdapter : public SearchAdapter {
public:
    CrossrefAdapter() : SearchAdapter(QStringLiteral("crossref")) {}
    QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) override;
};

class ArxivAdapter : public SearchAdapter {
public:
    ArxivAdapter() : SearchAdapter(QStringLiteral("arxiv")) {}
    QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) override;
};

class OpenAlexAdapter : public SearchAdapter {
public:
    OpenAlexAdapter() : SearchAdapter(QStringLiteral("openalex")) {}
    QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) override;
};

class PubmedAdapter : public SearchAdapter {
public:
    PubmedAdapter() : SearchAdapter(QStringLiteral("pubmed")) {}
    QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) override;
};

/** 知网/万方：无公开 API，明确不爬虫，仅手动导入兜底。 */
class CnkiManualAdapter : public SearchAdapter {
public:
    CnkiManualAdapter() : SearchAdapter(QStringLiteral("cnki-manual")) {}
    QList<NormalizedRecord> search(const QString& query, int page = 1, int limit = 10) override;
};

} // namespace PaperStudio::Bib
