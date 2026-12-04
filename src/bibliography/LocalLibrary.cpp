#include "LocalLibrary.h"

#include "BibParser.h"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QVector>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QDateTime>

namespace PaperStudio::Bib {

namespace {

QString defaultMetaPath(const QString& bibPath) {
    const QFileInfo fi(bibPath);
    return fi.absoluteDir().absoluteFilePath(
        fi.baseName() + QStringLiteral(".paper-meta.json"));
}

/** 过滤掉回收站条目（v6.1.0）。 */
QList<BibEntry> filterActive(const QMap<QString, BibEntry>& map) {
    QList<BibEntry> out;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        if (!it.value().trashed) out << it.value();
    }
    return out;
}

} // namespace

LocalLibrary::LocalLibrary(QString bibPath, QString metaPath)
    : m_bibPath(std::move(bibPath)),
      m_metaPath(metaPath.isEmpty() ? defaultMetaPath(m_bibPath) : std::move(metaPath)) {}

LibraryState LocalLibrary::setPaths(QString bibPath, QString metaPath) {
    m_bibPath = std::move(bibPath);
    m_metaPath = metaPath.isEmpty() ? defaultMetaPath(m_bibPath) : std::move(metaPath);
    return load();
}

LibraryState LocalLibrary::load() {
    LibraryState state;
    m_byKey.clear();
    m_byFingerprint.clear();
    m_meta.clear();
    QFile f(m_bibPath);
    if (!f.open(QIODevice::ReadOnly)) return state;
    const QString text = QString::fromUtf8(f.readAll());
    f.close();
    const ParseResult parsed = parseBib(text);
    for (const ParseIssue& issue : parsed.issues) {
        state.issues << QStringLiteral("L%1: %2").arg(issue.line).arg(issue.message);
    }
    QFile mf(m_metaPath);
    if (mf.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll());
        mf.close();
        const QJsonObject root = doc.object();
        m_groups.fromJson(root);  // v1 无 groups 数组时得到空树，兼容
        const QJsonObject entries = root.value(QStringLiteral("entries")).toObject();
        for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
            m_meta.insert(it.key(), it.value().toObject());
        }
    }
    for (BibEntry entry : parsed.entries) {
        const auto metaIt = m_meta.constFind(entry.key);
        if (metaIt != m_meta.constEnd()) entry.applyMeta(metaIt.value());
        indexAdd(entry);
    }
    state.entries = m_byKey.values();
    return state;
}

void LocalLibrary::save() const {
    QFileInfo fi(m_bibPath);
    fi.absoluteDir().mkpath(QStringLiteral("."));
    QSaveFile out(m_bibPath);
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(writeBib(m_byKey.values()).toUtf8());
    out.commit();

    QJsonObject entriesObj;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        entriesObj.insert(it.key(), it.value().toMeta());
    }
    QJsonObject root = m_groups.toJson();
    root.insert(QStringLiteral("version"), 2);
    root.insert(QStringLiteral("entries"), entriesObj);
    QSaveFile metaFile(m_metaPath);
    if (metaFile.open(QIODevice::WriteOnly)) {
        metaFile.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        metaFile.commit();
    }
}

void LocalLibrary::indexAdd(const BibEntry& entry) {
    m_byKey.insert(entry.key, entry);
    const QString fp = entry.fingerprint();
    if (!fp.isEmpty() && !m_byFingerprint.contains(fp)) m_byFingerprint.insert(fp, entry.key);
}

double LocalLibrary::similarity(const QString& a, const QString& b) {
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

QPair<BibEntry*, QString> LocalLibrary::findDuplicate(const BibEntry& entry) const {
    const QString fp = entry.fingerprint();
    if (!fp.isEmpty() && m_byFingerprint.contains(fp)) {
        auto it = m_byKey.constFind(m_byFingerprint.value(fp));
        if (it != m_byKey.constEnd()) {
            return {const_cast<BibEntry*>(&it.value()), QStringLiteral("fingerprint")};
        }
    }
    if (!entry.year().isEmpty()) {
        for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
            BibEntry* existing = const_cast<BibEntry*>(&it.value());
            if (existing->year() == entry.year()
                && similarity(existing->title(), entry.title()) >= 0.94) {
                return {existing, QStringLiteral("title-similarity")};
            }
        }
    }
    return {nullptr, {}};
}

void LocalLibrary::merge(BibEntry* target, const BibEntry& incoming) {
    if (!target) return;
    for (auto it = incoming.fields.constBegin(); it != incoming.fields.constEnd(); ++it) {
        if (it.key() == QStringLiteral("type") || it.key() == QStringLiteral("key")) continue;
        if (target->get(it.key()).isEmpty() && !it.value().isEmpty()) {
            target->fields.insert(it.key(), it.value());
        }
    }
    for (const QString& tag : incoming.tags) if (!target->tags.contains(tag)) target->tags << tag;
    QString sources = target->extra.value(QStringLiteral("sources"), target->source);
    const QStringList parts = sources.split(',');
    if (!parts.contains(incoming.source)) sources += QStringLiteral(",") + incoming.source;
    target->extra.insert(QStringLiteral("sources"), sources);
    if (target->pdfPath.isEmpty() && !incoming.pdfPath.isEmpty()) target->pdfPath = incoming.pdfPath;
}

AddOutcome LocalLibrary::add(const BibEntry& entry, bool dedup) {
    if (dedup) {
        const auto dup = findDuplicate(entry);
        if (dup.first) {
            merge(dup.first, entry);
            return {*dup.first, QStringLiteral("merged"), dup.first->key, dup.second};
        }
    }
    indexAdd(entry);
    return {entry, QStringLiteral("added"), {}, QStringLiteral("new")};
}

BibEntry* LocalLibrary::get(const QString& key) {
    if (!m_byKey.contains(key)) return nullptr;
    return &m_byKey[key];
}

const BibEntry* LocalLibrary::get(const QString& key) const {
    auto it = m_byKey.constFind(key);
    return it == m_byKey.constEnd() ? nullptr : &it.value();
}

QList<BibEntry> LocalLibrary::all() const { return filterActive(m_byKey); }

QList<BibEntry> LocalLibrary::search(const QString& query, int limit) const {
    const QString q = normalizeText(query);
    if (q.isEmpty()) return all().mid(0, limit);
    QVector<QPair<double, BibEntry>> scored;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        double score = 0.0;
        for (const QString& field : {QStringLiteral("title"), QStringLiteral("author"),
                                     QStringLiteral("year"), QStringLiteral("keywords"),
                                     QStringLiteral("abstract")}) {
            const QString v = normalizeText(it.value().get(field));
            if (v.isEmpty()) continue;
            if (v == q) score += 10;
            else if (v.contains(q)) score += 5;
            else score += similarity(v, q) * 2;
        }
        if (it.value().key.toLower() == q) score += 12;
        if (score > 0) scored.append({score, it.value()});
    }
    std::sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) {
        return a.first > b.first;
    });
    QList<BibEntry> out;
    for (int i = 0; i < qMin(limit, scored.size()); ++i) out << scored.at(i).second;
    return out;
}

// ---------------- v6.1.0 CRUD ----------------

QList<BibEntry> LocalLibrary::allIncludingTrashed() const {
    return m_byKey.values();
}

QList<BibEntry> LocalLibrary::trashedEntries() const {
    QList<BibEntry> out;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        if (it.value().trashed) out << it.value();
    }
    return out;
}

bool LocalLibrary::remove(const QString& key, bool toTrash) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    if (toTrash) {
        it.value().trashed = true;
        it.value().deletedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        return true;
    }
    const QString fp = it.value().fingerprint();  // 迭代器失效前先取指纹
    m_byKey.remove(key);
    if (m_byFingerprint.value(fp) == key) m_byFingerprint.remove(fp);
    return true;
}

bool LocalLibrary::restore(const QString& key) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().trashed = false;
    it.value().deletedAt.clear();
    return true;
}

bool LocalLibrary::purge(const QString& key) { return remove(key, false); }

bool LocalLibrary::update(const QString& key, const BibEntry& entry) {
    if (!m_byKey.contains(key)) return false;
    const QString oldFp = m_byKey.value(key).fingerprint();
    BibEntry updated = entry;
    updated.key = key;  // 键不可通过 update 修改
    m_byKey.insert(key, updated);
    if (m_byFingerprint.value(oldFp) == key) m_byFingerprint.remove(oldFp);
    const QString newFp = updated.fingerprint();
    if (!newFp.isEmpty() && !m_byFingerprint.contains(newFp)) {
        m_byFingerprint.insert(newFp, key);
    }
    return true;
}

bool LocalLibrary::renameKey(const QString& oldKey, const QString& newKey, QString* error) {
    if (!m_byKey.contains(oldKey)) {
        if (error) *error = QStringLiteral("原引用键不存在");
        return false;
    }
    if (newKey.isEmpty()) {
        if (error) *error = QStringLiteral("新引用键不能为空");
        return false;
    }
    if (m_byKey.contains(newKey)) {
        if (error) *error = QStringLiteral("新引用键已存在");
        return false;
    }
    BibEntry entry = m_byKey.take(oldKey);
    entry.key = newKey;
    entry.fields.insert(QStringLiteral("key"), newKey);
    m_byKey.insert(newKey, entry);
    const QString fp = entry.fingerprint();
    if (m_byFingerprint.value(fp) == oldKey) m_byFingerprint.insert(fp, newKey);
    // 迁移旁车 meta 到新键
    if (m_meta.contains(oldKey)) {
        m_meta.insert(newKey, m_meta.take(oldKey));
    }
    return true;
}

int LocalLibrary::batchUpdate(const QList<QPair<QString, BibEntry>>& updates) {
    int count = 0;
    for (const auto& pair : updates) {
        if (update(pair.first, pair.second)) ++count;
    }
    return count;
}

bool LocalLibrary::attachPdf(const QString& key, const QString& pdfPath) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().pdfPath = pdfPath;
    if (!pdfPath.isEmpty() && !it.value().attachments.contains(pdfPath)) {
        it.value().attachments.prepend(pdfPath);
    }
    return true;
}

bool LocalLibrary::setGroup(const QString& key, const QString& groupId) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().groupId = groupId;
    return true;
}

bool LocalLibrary::setRating(const QString& key, int rating) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().rating = qBound(0, rating, 5);
    return true;
}

bool LocalLibrary::setRead(const QString& key, bool read) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().read = read;
    return true;
}

bool LocalLibrary::setNotes(const QString& key, const QString& notes) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    it.value().notes = notes;
    return true;
}

} // namespace PaperStudio::Bib
