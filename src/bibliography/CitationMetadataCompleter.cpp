#include "CitationMetadataCompleter.h"

#include <QSet>

#include <algorithm>

namespace PaperStudio::Bib {
namespace {

const QStringList& fillableFields() {
    static const QStringList fields = {
        QStringLiteral("title"), QStringLiteral("author"), QStringLiteral("year"),
        QStringLiteral("journal"), QStringLiteral("booktitle"), QStringLiteral("publisher"),
        QStringLiteral("volume"), QStringLiteral("number"), QStringLiteral("pages"),
        QStringLiteral("doi"), QStringLiteral("url"), QStringLiteral("abstract"),
        QStringLiteral("keywords"), QStringLiteral("editor")
    };
    return fields;
}

int matchScore(const BibEntry& target, const BibEntry& candidate) {
    const QString doi = target.doi();
    if (!doi.isEmpty() && doi == candidate.doi()) return 100;

    const QString targetTitle = normalizeText(target.title());
    const QString candidateTitle = normalizeText(candidate.title());
    if (targetTitle.isEmpty() || candidateTitle.isEmpty()) return 0;
    if (targetTitle == candidateTitle) return 90;

    const QString targetFingerprint = titleFingerprint(target.title(), target.year());
    const QString candidateFingerprint = titleFingerprint(candidate.title(), candidate.year());
    if (!targetFingerprint.isEmpty() && targetFingerprint == candidateFingerprint) return 85;

    if (targetTitle.size() >= 12 && candidateTitle.size() >= 12) {
        if (targetTitle.contains(candidateTitle) || candidateTitle.contains(targetTitle)) return 70;
    }
    return 0;
}

} // namespace

QStringList CitationMetadataCompleter::missingFields(const BibEntry& entry) {
    QStringList missing;
    for (const QString& field : fillableFields()) {
        if (entry.get(field).trimmed().isEmpty()) missing.append(field);
    }
    return missing;
}

BibEntry CitationMetadataCompleter::complete(const BibEntry& target,
                                             const QList<BibEntry>& localCandidates,
                                             const QList<NormalizedRecord>& onlineCandidates,
                                             int* fieldsFilled) {
    BibEntry result = target;
    if (fieldsFilled) *fieldsFilled = 0;

    QList<QPair<int, BibEntry>> ranked;
    for (const BibEntry& candidate : localCandidates) {
        if (candidate.key == target.key) continue;
        const int score = matchScore(target, candidate);
        if (score > 0) ranked.append({score, candidate});
    }
    for (const NormalizedRecord& record : onlineCandidates) {
        BibEntry candidate = record.toBibEntry(target.key);
        const int score = matchScore(target, candidate);
        if (score > 0) ranked.append({score + 1, candidate}); // 在线源字段通常更完整
    }
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const QPair<int, BibEntry>& a, const QPair<int, BibEntry>& b) {
                         return a.first > b.first;
                     });

    int filled = 0;
    for (const QPair<int, BibEntry>& rankedEntry : ranked) {
        const BibEntry& candidate = rankedEntry.second;
        for (const QString& field : fillableFields()) {
            if (!result.get(field).trimmed().isEmpty()) continue;
            const QString value = candidate.get(field).trimmed();
            if (value.isEmpty()) continue;
            result.fields.insert(field, value);
            ++filled;
        }
        if (!missingFields(result).isEmpty()) continue;
        break;
    }
    if (fieldsFilled) *fieldsFilled = filled;
    return result;
}

MetadataCompletionReport CitationMetadataCompleter::completeLibrary(
    LocalLibrary* library,
    const QList<NormalizedRecord>& onlineCandidates) {
    MetadataCompletionReport report;
    if (!library) return report;

    const QList<BibEntry> all = library->all();
    report.scanned = all.size();
    for (const BibEntry& entry : all) {
        if (missingFields(entry).isEmpty()) continue;
        QList<BibEntry> candidates;
        for (const BibEntry& other : all) {
            if (other.key != entry.key) candidates.append(other);
        }
        int filled = 0;
        const BibEntry completed = complete(entry, candidates, onlineCandidates, &filled);
        if (filled <= 0) continue;

        BibEntry* stored = library->get(entry.key);
        if (!stored) continue;
        stored->fields = completed.fields;
        ++report.completed;
        report.fieldsFilled += filled;
        report.details.append(QStringLiteral("%1：补全 %2 个字段")
                                  .arg(entry.key).arg(filled));
    }
    return report;
}

} // namespace PaperStudio::Bib
