#pragma once

#include "BibEntry.h"
#include "LocalLibrary.h"
#include "SearchAdapter.h"

#include <QStringList>

namespace PaperStudio::Bib {

struct MetadataCompletionReport {
    int scanned = 0;
    int completed = 0;
    int fieldsFilled = 0;
    QStringList details;
};

/**
 * 引用文献信息补全系统：按 DOI / 标题指纹匹配同一条文献的不同来源，
 * 只填补缺失字段，不覆盖用户已经填写的内容。
 */
class CitationMetadataCompleter {
public:
    static QStringList missingFields(const BibEntry& entry);

    static BibEntry complete(const BibEntry& target,
                             const QList<BibEntry>& localCandidates,
                             const QList<NormalizedRecord>& onlineCandidates,
                             int* fieldsFilled = nullptr);

    static MetadataCompletionReport completeLibrary(
        LocalLibrary* library,
        const QList<NormalizedRecord>& onlineCandidates = {});
};

} // namespace PaperStudio::Bib
