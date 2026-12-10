#include "CitationService.h"
#include "CitationFormatter.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace PaperStudio::Bib {

namespace {
const QRegularExpression& citeRegex() {
    static const QRegularExpression re(
        QStringLiteral("\\\\(?:auto|paren|text)?cite[pt]?\\s*\\{([^{}]*)\\}"));
    return re;
}

const QRegularExpression& beginDocumentRegex() {
    static const QRegularExpression re(
        QStringLiteral("\\\\begin\\s*\\{\\s*document\\s*\\}"));
    return re;
}

/** 该位置是否处于行注释中（忽略 \% 转义）。 */
bool isLineComment(const QString& source, int pos) {
    const int lineStart = source.lastIndexOf(QChar('\n'), qMax(0, pos - 1)) + 1;
    for (int i = lineStart; i < pos; ++i) {
        if (source.at(i) != QChar('%')) continue;
        int backslashes = 0;
        for (int j = i - 1; j >= lineStart && source.at(j) == QChar('\\'); --j) ++backslashes;
        if (backslashes % 2 == 0) return true;
    }
    return false;
}
}

QString CiteOccurrence::display() const {
    return QStringLiteral("\\") + command + QChar('{') + keys.join(QChar(',')) + QChar('}');
}

QList<CiteOccurrence> CitationService::scanCitations(const QString& source) {
    QList<CiteOccurrence> out;
    QRegularExpressionMatchIterator it = citeRegex().globalMatch(source);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        CiteOccurrence occ;
        const QString whole = m.captured();
        const int brace = whole.indexOf(QChar('{'));
        occ.command = whole.mid(1, brace - 1).trimmed();
        occ.keys = m.captured(1).split(QRegularExpression(QStringLiteral("\\s*,\\s*")),
                                        Qt::SkipEmptyParts);
        for (QString& k : occ.keys) k = k.trimmed();
        occ.keys.removeAll(QString());
        occ.start = m.capturedStart();
        occ.end = m.capturedEnd();
        out << occ;
    }
    return out;
}

CiteOccurrence CitationService::citationAt(const QString& source, int offset, bool* found) {
    const QList<CiteOccurrence> occurrences = scanCitations(source);
    for (const CiteOccurrence& occ : occurrences) {
        if (occ.start <= offset && offset < occ.end) {
            if (found) *found = true;
            return occ;
        }
    }
    if (found) *found = false;
    return {};
}

HealthReport CitationService::checkHealth(const QString& source, const LocalLibrary& library) {
    HealthReport report;
    QSet<QString> cited;
    for (const CiteOccurrence& occ : scanCitations(source)) {
        report.occurrences << occ;
        if (occ.keys.isEmpty()) {
            report.emptyCitations << occ.display();
            continue;
        }
        for (const QString& key : occ.keys) {
            cited.insert(key);
            if (library.get(key) == nullptr) {
                const int line = source.left(occ.start).count(QChar('\n')) + 1;
                report.missing[key] << line;
            }
        }
    }
    for (const BibEntry& e : library.all()) {
        if (!cited.contains(e.key)) report.unreferenced << e.key;
    }
    report.unreferenced.sort();
    return report;
}

int CitationService::preambleSafeOffset(const QString& source, int offset, bool* adjusted) {
    if (adjusted) *adjusted = false;
    // 注释里可能出现假的 \begin{document}，取第一个真正生效的环境。
    int bodyStart = -1;
    QRegularExpressionMatchIterator it = beginDocumentRegex().globalMatch(source);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        if (isLineComment(source, match.capturedStart())) continue;
        bodyStart = match.capturedEnd();
        break;
    }
    if (bodyStart < 0) return offset;
    if (offset >= bodyStart) return offset;

    // 跳过空行与整行注释，避免把 \cite 插进注释或贴在 \begin{document} 尾部。
    int pos = bodyStart;
    while (pos < source.size()) {
        const int newline = source.indexOf(QChar('\n'), pos);
        const int lineEnd = (newline < 0) ? source.size() : newline;
        int first = pos;
        while (first < lineEnd && (source.at(first) == QChar(' ')
                                   || source.at(first) == QChar('\t')
                                   || source.at(first) == QChar('\r'))) ++first;
        if (first < lineEnd && source.at(first) != QChar('%')) {
            pos = first;
            break;
        }
        if (newline < 0) {
            pos = lineEnd;
            break;
        }
        pos = newline + 1;
    }
    if (adjusted) *adjusted = true;
    return qMin(pos, source.size());
}

QPair<QString, int> CitationService::insertCitation(const QString& source, int offset,
                                                     const QStringList& keys, const QString& command,
                                                     bool* movedFromPreamble) {
    QStringList clean;
    for (const QString& k : keys) if (!k.trimmed().isEmpty()) clean << k.trimmed();
    if (clean.isEmpty()) {
        if (movedFromPreamble) *movedFromPreamble = false;
        return {source, offset};
    }
    offset = preambleSafeOffset(source, offset, movedFromPreamble);
    bool inside = false;
    const CiteOccurrence existing = citationAt(source, offset, &inside);
    if (inside) {
        QStringList merged = existing.keys;
        for (const QString& k : clean) if (!merged.contains(k)) merged << k;
        const QString text = QStringLiteral("\\") + existing.command + QChar('{')
                             + merged.join(QChar(',')) + QChar('}');
        return {source.left(existing.start) + text + source.mid(existing.end),
                existing.start + text.size() - 1};
    }
    const QString text = QStringLiteral("\\") + command + QChar('{')
                         + clean.join(QChar(',')) + QChar('}');
    return {source.left(offset) + text + source.mid(offset), offset + text.size() - 1};
}

QString CitationService::formatLabel(const QList<BibEntry>& entries) {
    if (entries.isEmpty()) return QStringLiteral("[?]");
    QStringList nums;
    for (int i = 0; i < entries.size(); ++i) nums << QString::number(i + 1);
    return QChar('[') + nums.join(QChar(',')) + QChar(']');
}

namespace {

QString authorSurname(const BibEntry& entry) {
    const QStringList authors = entry.authors();
    if (authors.isEmpty()) return QStringLiteral("佚名");
    const QString first = authors.first().trimmed();
    if (first.isEmpty()) return QStringLiteral("佚名");
    if (first.contains(QLatin1Char(','))) return first.section(QLatin1Char(','), 0, 0).trimmed();
    const int space = first.lastIndexOf(QLatin1Char(' '));
    return space > 0 ? first.mid(space + 1).trimmed() : first;
}

QString authorYearLabel(const QList<BibEntry>& entries, const QString& styleId) {
    if (entries.isEmpty()) return QStringLiteral("[?]");
    QStringList authors;
    for (const BibEntry& e : entries) authors << authorSurname(e);
    QString name = authors.first();
    if (authors.size() > 1) {
        name += styleId == QStringLiteral("gbt7714-author-date") ? QStringLiteral("等")
                                                                 : QStringLiteral(" et al.");
    }
    const QString year = entries.first().year().trimmed();
    const bool chinese = styleId == QStringLiteral("gbt7714-author-date");
    const QString open = chinese ? QStringLiteral("（") : QStringLiteral("(");
    const QString sep = chinese ? QStringLiteral("，") : QStringLiteral(", ");
    const QString close = chinese ? QStringLiteral("）") : QStringLiteral(")");
    return open + name + sep + (year.isEmpty() ? QStringLiteral("n.d.") : year) + close;
}

} // namespace

QHash<QString, QString> CitationService::citationLabels(const QString& source,
                                                        const LocalLibrary& library,
                                                        const QString& styleId) {
    QHash<QString, QString> result;
    const QList<CiteOccurrence> occurrences = scanCitations(source);
    if (occurrences.isEmpty()) return result;

    QString family;
    for (const CitationStyle& s : CitationFormatter::styles()) {
        if (s.id == styleId) { family = s.family; break; }
    }
    const bool authorDate = family.contains(QStringLiteral("作者")) ||
                            family.contains(QStringLiteral("author"));
    const bool chineseStyle = styleId.startsWith(QStringLiteral("gbt7714"));

    QStringList orderedKeys;
    for (const CiteOccurrence& occ : occurrences) {
        for (const QString& key : occ.keys) {
            if (!key.trimmed().isEmpty() && !orderedKeys.contains(key.trimmed())) {
                orderedKeys << key.trimmed();
            }
        }
    }
    QHash<QString, int> keyIndex;
    for (int i = 0; i < orderedKeys.size(); ++i) keyIndex.insert(orderedKeys.at(i), i + 1);

    for (const CiteOccurrence& occ : occurrences) {
        QStringList indices;
        QList<BibEntry> entries;
        for (const QString& rawKey : occ.keys) {
            const QString key = rawKey.trimmed();
            if (key.isEmpty()) continue;
            indices << QString::number(keyIndex.value(key, 1));
            if (const BibEntry* e = library.get(key)) entries << *e;
        }
        const QString groupKey = occ.keys.join(QLatin1Char(','));
        if (authorDate) {
            result.insert(groupKey, authorYearLabel(entries, chineseStyle ? styleId : QString()));
        } else {
            if (indices.isEmpty()) indices << QStringLiteral("?");
            result.insert(groupKey, QChar('[') + indices.join(QChar(',')) + QChar(']'));
        }
    }
    return result;
}

QString CitationService::citationCommandForStyle(const QString& styleId) {
    QString family;
    for (const CitationStyle& s : CitationFormatter::styles()) {
        if (s.id == styleId) { family = s.family; break; }
    }
    const bool authorDate = family.contains(QStringLiteral("作者")) ||
                            family.contains(QStringLiteral("author"));
    return authorDate ? QStringLiteral("citep") : QStringLiteral("cite");
}

// ---------------- 引用编辑与参考文献列表 ----------------

QPair<QString, int> CitationService::updateCitation(const QString& source,
                                                    const CiteOccurrence& occurrence,
                                                    const QStringList& addKeys,
                                                    const QStringList& removeKeys) {
    // 校验 occurrence 仍然对应当前源码，避免拿过期位置改坏文档。
    // 不直接比对 display()：原源码可能写成 \cite{a, b}，与规范化文本不等。
    if (occurrence.start < 0 || occurrence.end > source.size() || occurrence.start >= occurrence.end) {
        return {source, occurrence.start};
    }
    bool matched = false;
    for (const CiteOccurrence& occ : scanCitations(source)) {
        if (occ.start == occurrence.start && occ.end == occurrence.end) {
            matched = true;
            break;
        }
    }
    if (!matched) return {source, occurrence.start};

    QStringList keys = occurrence.keys;
    for (const QString& raw : removeKeys) {
        const QString k = raw.trimmed();
        if (k.isEmpty()) continue;
        keys.removeAll(k);
    }
    for (const QString& raw : addKeys) {
        const QString k = raw.trimmed();
        if (k.isEmpty() || keys.contains(k)) continue;
        keys << k;
    }

    if (keys.isEmpty()) {
        // 清空后不留下 \cite{} 空命令——直接整条移除。
        return {source.left(occurrence.start) + source.mid(occurrence.end), occurrence.start};
    }

    const QString text = QStringLiteral("\\") + occurrence.command + QChar('{')
                         + keys.join(QChar(',')) + QChar('}');
    return {source.left(occurrence.start) + text + source.mid(occurrence.end),
            occurrence.start + text.size() - 1};
}

QPair<QString, int> CitationService::removeKeyFromCitations(const QString& source,
                                                            const QString& key) {
    const QString target = key.trimmed();
    if (target.isEmpty()) return {source, 0};

    // 从后往前替换，避免前面的替换让后面的偏移失效。
    QList<CiteOccurrence> occurrences = scanCitations(source);
    int changed = 0;
    QString result = source;
    for (int i = occurrences.size() - 1; i >= 0; --i) {
        const CiteOccurrence& occ = occurrences.at(i);
        if (!occ.keys.contains(target)) continue;
        const auto updated = updateCitation(result, occ, {}, {target});
        result = updated.first;
        ++changed;
    }
    return {result, changed};
}

QPair<QString, int> CitationService::renameKeyInCitations(const QString& source,
                                                          const QString& oldKey,
                                                          const QString& newKey) {
    const QString from = oldKey.trimmed();
    const QString to = newKey.trimmed();
    if (from.isEmpty() || to.isEmpty() || from == to) return {source, 0};

    QList<CiteOccurrence> occurrences = scanCitations(source);
    int changed = 0;
    QString result = source;
    for (int i = occurrences.size() - 1; i >= 0; --i) {
        const CiteOccurrence& occ = occurrences.at(i);
        if (!occ.keys.contains(from)) continue;
        QStringList keys = occ.keys;
        for (QString& k : keys) {
            if (k == from) k = to;
        }
        const QString text = QStringLiteral("\\") + occ.command + QChar('{')
                             + keys.join(QChar(',')) + QChar('}');
        result = result.left(occ.start) + text + result.mid(occ.end);
        ++changed;
    }
    return {result, changed};
}

CitationService::CitedBibliography CitationService::collectCited(const QString& source,
                                                                 const LocalLibrary& library) {
    CitedBibliography out;
    QStringList ordered;
    for (const CiteOccurrence& occ : scanCitations(source)) {
        for (const QString& raw : occ.keys) {
            const QString key = raw.trimmed();
            if (key.isEmpty() || ordered.contains(key)) continue;
            ordered << key;
        }
    }

    QSet<QString> citedSet;
    for (const QString& key : ordered) {
        citedSet.insert(key);
        if (const BibEntry* e = library.get(key)) {
            out.entries << *e;
        } else {
            out.missingKeys << key;
        }
    }

    for (const BibEntry& e : library.all()) {
        if (!citedSet.contains(e.key)) out.uncitedKeys << e.key;
    }
    out.uncitedKeys.sort();
    return out;
}

CitationService::BibliographyPreview CitationService::bibliographyPreview(const QString& source,
                                                                          const LocalLibrary& library,
                                                                          const QString& styleId,
                                                                          const FormatOptions& options) {
    BibliographyPreview preview;
    const CitedBibliography cited = collectCited(source, library);
    preview.missingKeys = cited.missingKeys;
    preview.entryCount = cited.entries.size();

    QStringList lines;
    for (int i = 0; i < cited.entries.size(); ++i) {
        lines << CitationFormatter::format(cited.entries.at(i), styleId, i + 1, options);
    }
    preview.text = lines.join(QStringLiteral("\n"));

    if (!cited.missingKeys.isEmpty()) {
        preview.text += QStringLiteral("\n\n%% 断链引用（库中无此条目）：%1")
                            .arg(cited.missingKeys.join(QStringLiteral(", ")));
    }
    return preview;
}

} // namespace PaperStudio::Bib
