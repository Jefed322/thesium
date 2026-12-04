#pragma once

#include "BibEntry.h"
#include "online/SearchAdapter.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

struct FullTextCandidate {
    QString url;
    QString source;
    QString licenseNote;
};

/**
 * 开放源全文定位：仅从 arXiv / PubMed / Crossref / OpenAlex 返回的元数据中
 * 提取 PDF 直链，不做任何绕过权限的抓取或下载。
 */
class FullTextLocator {
public:
    explicit FullTextLocator(QString cachePath, int ttlSeconds = 3600);

    QList<FullTextCandidate> find(const BibEntry& entry,
                                  const QStringList& sources = {});

private:
    QString m_cachePath;
    int m_ttl;
};

} // namespace PaperStudio::Bib
