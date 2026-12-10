#include "LibraryQuery.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QHash>
#include <QRegularExpression>
#include <algorithm>

namespace PaperStudio::Bib {

namespace {

/** 取条目的可检索文本集合（按字段范围）。 */
QStringList valuesForField(const BibEntry& entry, QueryField field) {
    switch (field) {
    case QueryField::Title:
        return {entry.title()};
    case QueryField::Author:
        return {entry.get(QStringLiteral("author"))};
    case QueryField::Year:
        return {entry.year()};
    case QueryField::Journal: {
        const QString journal = entry.get(QStringLiteral("journal"));
        const QString booktitle = entry.get(QStringLiteral("booktitle"));
        if (journal.isEmpty()) return {booktitle};
        if (booktitle.isEmpty()) return {journal};
        return {journal, booktitle};
    }
    case QueryField::Keywords:
        return {entry.get(QStringLiteral("keywords"))};
    case QueryField::Abstract:
        return {entry.get(QStringLiteral("abstract"))};
    case QueryField::Key:
        return {entry.key};
    case QueryField::Doi:
        return {entry.doi()};
    case QueryField::Notes:
        return {entry.notes};
    case QueryField::Tags:
        return entry.tags;
    case QueryField::Any:
        break;
    }

    // Any：全部 .bib 字段 + 旁车可检索字段。
    QStringList out;
    for (auto it = entry.fields.constBegin(); it != entry.fields.constEnd(); ++it) {
        if (it.key() == QStringLiteral("type") || it.key() == QStringLiteral("key")) continue;
        out << it.value();
    }
    out << entry.key << entry.notes << entry.tags;
    return out;
}

QString fold(const QString& value, bool caseSensitive) {
    return caseSensitive ? value : value.toLower();
}

int yearOf(const BibEntry& entry) {
    bool ok = false;
    const int y = entry.year().trimmed().toInt(&ok);
    return ok ? y : 0;
}

QString sortKeyOf(const BibEntry& entry, SortField field) {
    switch (field) {
    case SortField::Title:
        return normalizeText(entry.title());
    case SortField::Author:
        return normalizeText(entry.authors().value(0));
    case SortField::Year:
        return entry.year().trimmed();
    case SortField::Journal:
        return normalizeText(entry.get(QStringLiteral("journal")));
    case SortField::Rating:
        return QString::number(entry.rating);
    case SortField::Key:
        return entry.key;
    case SortField::Relevance:
        break;
    }
    return {};
}

/** 解析 `field:值` 前缀；无法识别返回空串。 */
QueryField prefixField(const QString& prefix) {
    static const QHash<QString, QueryField> map {
        {QStringLiteral("title"), QueryField::Title},
        {QStringLiteral("t"), QueryField::Title},
        {QStringLiteral("author"), QueryField::Author},
        {QStringLiteral("a"), QueryField::Author},
        {QStringLiteral("year"), QueryField::Year},
        {QStringLiteral("y"), QueryField::Year},
        {QStringLiteral("journal"), QueryField::Journal},
        {QStringLiteral("j"), QueryField::Journal},
        {QStringLiteral("keywords"), QueryField::Keywords},
        {QStringLiteral("kw"), QueryField::Keywords},
        {QStringLiteral("abstract"), QueryField::Abstract},
        {QStringLiteral("key"), QueryField::Key},
        {QStringLiteral("doi"), QueryField::Doi},
        {QStringLiteral("notes"), QueryField::Notes},
        {QStringLiteral("tag"), QueryField::Tags},
        {QStringLiteral("tags"), QueryField::Tags},
    };
    return map.value(prefix.toLower(), QueryField::Any);
}

/** 切分输入：保留双引号短语，识别 `field:value`。 */
struct Token {
    QString text;
    QueryField field = QueryField::Any;
};

QList<Token> tokenize(const QString& input) {
    QList<Token> tokens;
    static const QRegularExpression re(
        QStringLiteral("\"([^\"]*)\"|(\\S+)"));
    QRegularExpressionMatchIterator it = re.globalMatch(input);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (!m.captured(1).isNull()) {
            const QString phrase = m.captured(1).trimmed();
            if (!phrase.isEmpty()) tokens << Token{phrase, QueryField::Any};
            continue;
        }
        const QString word = m.captured(2).trimmed();
        if (word.isEmpty()) continue;
        const int colon = word.indexOf(QChar(':'));
        if (colon > 0 && colon + 1 < word.size()) {
            const QueryField f = prefixField(word.left(colon));
            if (f != QueryField::Any) {
                tokens << Token{word.mid(colon + 1).trimmed(), f};
                continue;
            }
        }
        tokens << Token{word, QueryField::Any};
    }
    return tokens;
}

} // namespace

QString queryFieldName(QueryField field) {
    switch (field) {
    case QueryField::Any: return QStringLiteral("any");
    case QueryField::Title: return QStringLiteral("title");
    case QueryField::Author: return QStringLiteral("author");
    case QueryField::Year: return QStringLiteral("year");
    case QueryField::Journal: return QStringLiteral("journal");
    case QueryField::Keywords: return QStringLiteral("keywords");
    case QueryField::Abstract: return QStringLiteral("abstract");
    case QueryField::Key: return QStringLiteral("key");
    case QueryField::Doi: return QStringLiteral("doi");
    case QueryField::Notes: return QStringLiteral("notes");
    case QueryField::Tags: return QStringLiteral("tags");
    }
    return QStringLiteral("any");
}

QueryField queryFieldFromName(const QString& name) {
    const QueryField f = prefixField(name);
    return f;
}

bool LibraryQuery::isEmpty() const {
    return phrases.isEmpty()
        && groupId.isEmpty()
        && tags.isEmpty()
        && minRating <= 0
        && read == ReadFilter::Any
        && yearFrom <= 0
        && yearTo <= 0
        && !requireAttachment
        && !onlyTrashed;
}

QStringList LibraryQuery::fieldValues(const BibEntry& entry) const {
    return valuesForField(entry, field);
}

bool LibraryQuery::passesFilters(const BibEntry& entry) const {
    if (onlyTrashed != entry.trashed) return false;

    if (!groupId.isEmpty()) {
        if (groupId == QStringLiteral("__ungrouped__")) {
            if (!entry.groupId.isEmpty()) return false;
        } else if (entry.groupId != groupId) {
            return false;
        }
    }

    for (const QString& tag : tags) {
        if (!entry.tags.contains(tag, Qt::CaseInsensitive)) return false;
    }

    if (minRating > 0 && entry.rating < minRating) return false;

    if (read == ReadFilter::Read && !entry.read) return false;
    if (read == ReadFilter::Unread && entry.read) return false;

    if (yearFrom > 0 || yearTo > 0) {
        const int y = yearOf(entry);
        if (y <= 0) return false;                 // 年份缺失不满足区间筛选
        if (yearFrom > 0 && y < yearFrom) return false;
        if (yearTo > 0 && y > yearTo) return false;
    }

    if (requireAttachment && entry.attachments.isEmpty() && entry.pdfPath.isEmpty()) return false;

    return true;
}

double LibraryQuery::score(const BibEntry& entry) const {
    if (phrases.isEmpty()) return 1.0;

    const QStringList values = fieldValues(entry);
    double total = 0.0;
    int hitCount = 0;

    for (const QString& phrase : phrases) {
        const QString needle = fold(phrase, caseSensitive);
        if (needle.isEmpty()) continue;
        double best = 0.0;
        for (const QString& raw : values) {
            if (raw.isEmpty()) continue;
            const QString value = fold(raw, caseSensitive);
            if (value == needle) {
                best = qMax(best, 10.0);
            } else if (value.contains(needle)) {
                best = qMax(best, 5.0);
            }
        }
        // key 精确命中额外加权，跨字段检索时尤其有用。
        if (field == QueryField::Any && fold(entry.key, caseSensitive) == needle) {
            best = qMax(best, 12.0);
        }
        if (best > 0.0) {
            ++hitCount;
            total += best;
        }
    }

    if (hitCount == 0) return 0.0;
    if (mode == MatchMode::All && hitCount < phrases.size()) return 0.0;
    return total;
}

bool LibraryQuery::matches(const BibEntry& entry) const {
    if (!passesFilters(entry)) return false;
    if (phrases.isEmpty()) return true;
    return score(entry) > 0.0;
}

LibraryQuery LibraryQuery::fromText(const QString& text) {
    LibraryQuery q;
    const QList<Token> tokens = tokenize(text.trimmed());
    if (tokens.isEmpty()) return q;

    // 全部 token 共享同一字段范围时收敛为字段检索；混用时退回 Any。
    QueryField common = tokens.first().field;
    bool uniform = true;
    for (const Token& t : tokens) {
        if (t.field != common) { uniform = false; break; }
    }
    q.field = uniform ? common : QueryField::Any;
    for (const Token& t : tokens) q.phrases << t.text;
    if (text.contains(QChar('"')) && q.phrases.size() == 1) q.mode = MatchMode::Phrase;
    return q;
}

QList<BibEntry> runQuery(const QList<BibEntry>& entries, const LibraryQuery& query) {
    QList<QPair<double, BibEntry>> scored;
    scored.reserve(entries.size());
    for (const BibEntry& entry : entries) {
        if (!query.matches(entry)) continue;
        scored.append({query.score(entry), entry});
    }

    const bool byRelevance = query.sort == SortField::Relevance;
    std::stable_sort(scored.begin(), scored.end(),
        [&](const QPair<double, BibEntry>& a, const QPair<double, BibEntry>& b) {
            if (byRelevance) {
                if (!qFuzzyCompare(a.first, b.first)) return a.first > b.first;
                return a.second.key < b.second.key;   // 同分按 key 稳定排序
            }
            const QString ka = sortKeyOf(a.second, query.sort);
            const QString kb = sortKeyOf(b.second, query.sort);
            if (ka == kb) return a.second.key < b.second.key;
            return query.order == Qt::AscendingOrder ? ka < kb : ka > kb;
        });

    QList<BibEntry> out;
    const int take = query.limit < 0 ? scored.size() : qMin(query.limit, scored.size());
    for (int i = 0; i < take; ++i) out << scored.at(i).second;
    return out;
}

} // namespace PaperStudio::Bib
