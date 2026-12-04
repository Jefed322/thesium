#pragma once

#include "BibEntry.h"

#include <QList>

namespace PaperStudio::Bib {

struct DuplicatePair {
    QString keyA;
    QString keyB;
    double score = 0.0;
    QString reason;   // fingerprint / title-similarity
};

/** 文本相似度（归一化后 Levenshtein），供查重复用。 */
double bibTextSimilarity(const QString& a, const QString& b);

/** 扫描库内重复条目，按分数降序。threshold 默认 0.94。 */
QList<DuplicatePair> findDuplicates(const QList<BibEntry>& entries,
                                    double threshold = 0.94);

} // namespace PaperStudio::Bib
