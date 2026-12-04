#include "DuplicateFinder.h"

#include <QVector>
#include <algorithm>

namespace PaperStudio::Bib {

double bibTextSimilarity(const QString& a, const QString& b) {
    const QString x = normalizeText(a).left(200);
    const QString y = normalizeText(b).left(200);
    if (x.isEmpty() || y.isEmpty()) return 0.0;
    QVector<int> prev(y.size() + 1), cur(y.size() + 1);
    for (int j = 0; j <= y.size(); ++j) prev[j] = j;
    for (int i = 1; i <= x.size(); ++i) {
        cur[0] = i;
        for (int j = 1; j <= y.size(); ++j) {
            const int cost = x.at(i - 1) == y.at(j - 1) ? 0 : 1;
            cur[j] = qMin(qMin(cur[j - 1] + 1, prev[j] + 1), prev[j - 1] + cost);
        }
        prev.swap(cur);
    }
    const int maxLen = qMax(x.size(), y.size());
    return maxLen == 0 ? 1.0 : 1.0 - double(prev[y.size()]) / maxLen;
}

QList<DuplicatePair> findDuplicates(const QList<BibEntry>& entries, double threshold) {
    QList<DuplicatePair> out;
    for (int i = 0; i < entries.size(); ++i) {
        for (int j = i + 1; j < entries.size(); ++j) {
            const BibEntry& a = entries.at(i);
            const BibEntry& b = entries.at(j);
            DuplicatePair pair;
            pair.keyA = a.key;
            pair.keyB = b.key;
            if (!a.doi().isEmpty() && a.doi() == b.doi()) {
                pair.score = 1.0;
                pair.reason = QStringLiteral("fingerprint");
            } else if (!a.year().isEmpty() && a.year() == b.year()) {
                const double s = bibTextSimilarity(a.title(), b.title());
                if (s < threshold) continue;
                pair.score = s;
                pair.reason = QStringLiteral("title-similarity");
            } else {
                continue;
            }
            out << pair;
        }
    }
    std::sort(out.begin(), out.end(), [](const DuplicatePair& a, const DuplicatePair& b) {
        return a.score > b.score;
    });
    return out;
}

} // namespace PaperStudio::Bib
