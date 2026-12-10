#include "LocalLibrary.h"

#include "BibParser.h"
#include "BibValidator.h"

#include <algorithm>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QVector>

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

    const QFileInfo fi(m_bibPath);
    if (!fi.exists()) {
        // 正常的空库：清空内存并记录「文件缺失」，调用方不应把它当错误弹窗。
        m_byKey.clear();
        m_byFingerprint.clear();
        m_meta.clear();
        m_groups = LibraryGroups();
        m_smartGroups = SmartGroupSet();
        state.fileMissing = true;
        captureBase();
        return state;
    }

    QFile f(m_bibPath);
    if (!f.open(QIODevice::ReadOnly)) {
        // 存在但读不了（权限/被占用/锁文件）：**保留内存现状**，避免调用方
        // 误以为「空库」后一次 save() 把用户文件清空。
        state.error = QStringLiteral("无法读取文献库 %1：%2").arg(m_bibPath, f.errorString());
        state.entries = m_byKey.values();
        return state;
    }
    const QByteArray data = f.readAll();
    f.close();

    m_byKey.clear();
    m_byFingerprint.clear();
    m_meta.clear();
    m_groups = LibraryGroups();
    m_smartGroups = SmartGroupSet();

    QString text = QString::fromUtf8(data);
    if (text.contains(QChar(0xFFFD))) {
        state.issues << QStringLiteral("文件包含非法 UTF-8 字节，已按替换字符解析；"
                                       "建议检查文件编码（UTF-8 / GB18030）后重新保存");
    }

    const ParseResult parsed = parseBib(text);
    for (const ParseIssue& issue : parsed.issues) {
        state.issues << QStringLiteral("L%1: %2").arg(issue.line).arg(issue.message);
    }

    QFile mf(m_metaPath);
    if (mf.open(QIODevice::ReadOnly)) {
        const QByteArray metaData = mf.readAll();
        mf.close();
        QJsonParseError perr{};
        const QJsonDocument doc = QJsonDocument::fromJson(metaData, &perr);
        if (perr.error != QJsonParseError::NoError) {
            state.issues << QStringLiteral("旁车元数据文件损坏（%1），分组/星级/笔记已忽略")
                                .arg(perr.errorString());
        } else {
            const QJsonObject root = doc.object();
            m_groups.fromJson(root);  // v1 无 groups 数组时得到空树，兼容
            m_smartGroups.fromJson(root.value(QStringLiteral("smartGroups")).toArray());
            const QJsonObject entries = root.value(QStringLiteral("entries")).toObject();
            for (auto it = entries.constBegin(); it != entries.constEnd(); ++it) {
                m_meta.insert(it.key(), it.value().toObject());
            }
        }
    }

    for (BibEntry entry : parsed.entries) {
        const auto metaIt = m_meta.constFind(entry.key);
        if (metaIt != m_meta.constEnd()) entry.applyMeta(metaIt.value());
        indexAdd(entry);
    }
    state.entries = m_byKey.values();
    captureBase();
    return state;
}

void LocalLibrary::captureBase() const {
    m_base = m_byKey;
    m_baseStamp = stampOf(m_bibPath);
}

void LocalLibrary::save() const { saveChecked(nullptr); }

bool LocalLibrary::saveChecked(QString* error) const {
    m_lastSaveError.clear();
    const auto fail = [this, error](const QString& msg) {
        m_lastSaveError = msg;
        if (error) *error = msg;
        return false;
    };

    const QFileInfo fi(m_bibPath);
    if (!fi.absoluteDir().mkpath(QStringLiteral("."))) {
        return fail(QStringLiteral("无法创建目录：%1").arg(fi.absolutePath()));
    }

    // 覆盖前先留一份 .bak；备份失败不阻断保存（只读目录等场景）。
    if (fi.exists()) {
        const QString bak = m_bibPath + QStringLiteral(".bak");
        QFile::remove(bak);
        QFile::copy(m_bibPath, bak);
    }

    QSaveFile out(m_bibPath);
    if (!out.open(QIODevice::WriteOnly)) {
        return fail(QStringLiteral("无法写入文献库 %1：%2").arg(m_bibPath, out.errorString()));
    }
    out.write(writeBib(m_byKey.values()).toUtf8());
    if (!out.commit()) {
        return fail(QStringLiteral("保存文献库失败 %1：%2").arg(m_bibPath, out.errorString()));
    }

    QJsonObject entriesObj;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        entriesObj.insert(it.key(), it.value().toMeta());
    }
    QJsonObject root = m_groups.toJson();
    root.insert(QStringLiteral("version"), 2);
    root.insert(QStringLiteral("entries"), entriesObj);
    root.insert(QStringLiteral("smartGroups"), m_smartGroups.toJson());
    QSaveFile metaFile(m_metaPath);
    if (!metaFile.open(QIODevice::WriteOnly)) {
        return fail(QStringLiteral("无法写入元数据 %1：%2")
                        .arg(m_metaPath, metaFile.errorString()));
    }
    metaFile.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!metaFile.commit()) {
        return fail(QStringLiteral("保存元数据失败 %1：%2")
                        .arg(m_metaPath, metaFile.errorString()));
    }

    captureBase();
    return true;
}

void LocalLibrary::indexAdd(const BibEntry& entry) {
    m_byKey.insert(entry.key, entry);
    const QString fp = entry.fingerprint();
    if (!fp.isEmpty() && !m_byFingerprint.contains(fp)) m_byFingerprint.insert(fp, entry.key);
}

void LocalLibrary::reindex() {
    m_byFingerprint.clear();
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        const QString fp = it.value().fingerprint();
        if (!fp.isEmpty() && !m_byFingerprint.contains(fp)) m_byFingerprint.insert(fp, it.key());
    }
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

QString LocalLibrary::uniqueKey(const QString& wanted, const QMap<QString, BibEntry>& existing) {
    if (!existing.contains(wanted)) return wanted;
    for (int i = 2; i < 10000; ++i) {
        const QString candidate = QStringLiteral("%1-%2").arg(wanted).arg(i);
        if (!existing.contains(candidate)) return candidate;
    }
    return wanted + QStringLiteral("-") + QString::number(QDateTime::currentMSecsSinceEpoch());
}

AddOutcome LocalLibrary::add(const BibEntry& entry, bool dedup, KeyConflict policy) {
    if (dedup) {
        const auto dup = findDuplicate(entry);
        if (dup.first) {
            merge(dup.first, entry);
            return {*dup.first, QStringLiteral("merged"), dup.first->key, dup.second};
        }
    }

    BibEntry incoming = entry;
    if (incoming.key.trimmed().isEmpty()) {
        // 空键会破坏 .bib 与索引；给一个稳定占位键而不是静默写入空 key。
        incoming.key = uniqueKey(QStringLiteral("unnamed"), m_byKey);
        incoming.fields.insert(QStringLiteral("key"), incoming.key);
    }

    if (m_byKey.contains(incoming.key)) {
        switch (policy) {
        case KeyConflict::Overwrite:
            indexAdd(incoming);
            return {incoming, QStringLiteral("added"), incoming.key, QStringLiteral("overwrite")};
        case KeyConflict::Reject:
            return {incoming, QStringLiteral("rejected"), incoming.key,
                    QStringLiteral("key-exists")};
        case KeyConflict::Rename: {
            BibEntry renamed = incoming;
            renamed.key = uniqueKey(incoming.key, m_byKey);
            renamed.fields.insert(QStringLiteral("key"), renamed.key);
            indexAdd(renamed);
            return {renamed, QStringLiteral("renamed"), incoming.key,
                    QStringLiteral("key-exists")};
        }
        }
    }

    indexAdd(incoming);
    return {incoming, QStringLiteral("added"), {}, QStringLiteral("new")};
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

QList<BibEntry> LocalLibrary::search(const QString& queryText, int limit) const {
    LibraryQuery q = LibraryQuery::fromText(queryText);
    q.limit = limit;
    return runQuery(all(), q);
}

QList<BibEntry> LocalLibrary::query(const LibraryQuery& q) const {
    // 传含回收站的完整集合，由 LibraryQuery 的 onlyTrashed 决定取舍。
    return runQuery(allIncludingTrashed(), q);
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
    m_meta.remove(key);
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
    updated.fields.insert(QStringLiteral("key"), key);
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

bool LocalLibrary::setTags(const QString& key, const QStringList& tags) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    QStringList clean;
    for (const QString& t : tags) {
        const QString v = t.trimmed();
        if (!v.isEmpty() && !clean.contains(v, Qt::CaseInsensitive)) clean << v;
    }
    it.value().tags = clean;
    return true;
}

bool LocalLibrary::addTag(const QString& key, const QString& tag) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    const QString v = tag.trimmed();
    if (v.isEmpty()) return false;
    if (it.value().tags.contains(v, Qt::CaseInsensitive)) return true;
    it.value().tags << v;
    return true;
}

bool LocalLibrary::removeTag(const QString& key, const QString& tag) {
    auto it = m_byKey.find(key);
    if (it == m_byKey.end()) return false;
    const QString v = tag.trimmed();
    bool changed = false;
    for (int i = it.value().tags.size() - 1; i >= 0; --i) {
        if (it.value().tags.at(i).compare(v, Qt::CaseInsensitive) == 0) {
            it.value().tags.removeAt(i);
            changed = true;
        }
    }
    return changed;
}

// ---------------- 外部修改检测与合并 ----------------

ExternalChange LocalLibrary::externalChange() const {
    return detectExternalChange(m_bibPath, m_baseStamp);
}

MergeReport LocalLibrary::mergeExternal(QString* error) {
    MergeReport report;
    QFile f(m_bibPath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取文献库 %1：%2").arg(m_bibPath, f.errorString());
        return report;
    }
    const QByteArray data = f.readAll();
    f.close();

    const ParseResult parsed = parseBib(QString::fromUtf8(data));
    QList<BibEntry> disk;
    for (BibEntry e : parsed.entries) {
        const auto it = m_meta.constFind(e.key);
        if (it != m_meta.constEnd()) e.applyMeta(it.value());
        disk << e;
    }

    const QList<BibEntry> merged = mergeEntries(m_base, disk, m_byKey.values(), &report);

    m_byKey.clear();
    m_byFingerprint.clear();
    for (const BibEntry& e : merged) indexAdd(e);

    // 新基线 = 当前磁盘内容：下一次合并以磁盘现状为共同祖先。
    m_base.clear();
    for (const BibEntry& e : disk) m_base.insert(e.key, e);
    m_baseStamp = stampOf(m_bibPath);

    return report;
}

QList<QPair<QString, QString>> LocalLibrary::validateAll(bool checkFiles) const {
    QList<QPair<QString, QString>> out;
    for (auto it = m_byKey.constBegin(); it != m_byKey.constEnd(); ++it) {
        const ValidationReport r = validateEntry(it.value(), checkFiles);
        if (r.issues.isEmpty()) continue;
        out << qMakePair(it.key(), r.summary());
    }
    return out;
}

} // namespace PaperStudio::Bib
