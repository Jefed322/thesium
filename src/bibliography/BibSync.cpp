#include "BibSync.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace PaperStudio::Bib {

namespace {

QString sha256Of(const QByteArray& data) {
    return QString::fromLatin1(
        QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QMap<QString, BibEntry> toMap(const QList<BibEntry>& entries) {
    QMap<QString, BibEntry> map;
    for (const BibEntry& e : entries) map.insert(e.key, e);
    return map;
}

} // namespace

FileStamp stampOf(const QString& path) {
    FileStamp stamp;
    QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) return stamp;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        // 存在但读不了：只填元信息，sha256 留空，交给 detectExternalChange 报 Unreadable。
        stamp.size = fi.size();
        stamp.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
        return stamp;
    }
    const QByteArray data = f.readAll();
    f.close();
    stamp.size = data.size();
    stamp.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
    stamp.sha256 = sha256Of(data);
    return stamp;
}

QString externalChangeName(ExternalChange change) {
    switch (change) {
    case ExternalChange::None: return QStringLiteral("无变化");
    case ExternalChange::Modified: return QStringLiteral("已被外部修改");
    case ExternalChange::Deleted: return QStringLiteral("已被外部删除");
    case ExternalChange::Unreadable: return QStringLiteral("无法读取");
    case ExternalChange::Unknown: return QStringLiteral("未知");
    }
    return QStringLiteral("未知");
}

ExternalChange detectExternalChange(const QString& path, const FileStamp& baseline) {
    if (!baseline.valid()) return ExternalChange::Unknown;
    const QFileInfo fi(path);
    if (!fi.exists()) return ExternalChange::Deleted;
    if (!fi.isFile()) return ExternalChange::Unreadable;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return ExternalChange::Unreadable;
    const QByteArray data = f.readAll();
    f.close();

    // 先比 size/mtime，命中就直接判定，省一次哈希。
    if (data.size() == baseline.size
        && fi.lastModified().toMSecsSinceEpoch() == baseline.mtimeMs) {
        return ExternalChange::None;
    }
    if (sha256Of(data) == baseline.sha256) return ExternalChange::None;
    return ExternalChange::Modified;
}

QString conflictKindName(ConflictKind kind) {
    switch (kind) {
    case ConflictKind::BothModified: return QStringLiteral("双方都修改");
    case ConflictKind::KeyCollision: return QStringLiteral("引用键冲突");
    case ConflictKind::DeletedExternally: return QStringLiteral("外部已删除");
    case ConflictKind::DeletedLocally: return QStringLiteral("本地已删除");
    }
    return QStringLiteral("冲突");
}

QString entrySignature(const BibEntry& entry) {
    // 用规范化 JSON 而非 toBib()：字段顺序变化不应被当作"内容改动"。
    QJsonObject obj;
    obj.insert(QStringLiteral("bib"), entry.toBib());
    obj.insert(QStringLiteral("meta"), entry.toMeta());
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    return sha256Of(data);
}

QString MergeReport::summary() const {
    QStringList parts;
    if (added > 0) parts << QStringLiteral("新增 %1").arg(added);
    if (updated > 0) parts << QStringLiteral("更新 %1").arg(updated);
    if (removed > 0) parts << QStringLiteral("移除 %1").arg(removed);
    if (kept > 0) parts << QStringLiteral("保留本地 %1").arg(kept);
    QString text = parts.isEmpty() ? QStringLiteral("无变化") : parts.join(QStringLiteral("，"));
    if (!conflicts.isEmpty()) text += QStringLiteral("；%1 处冲突待处理").arg(conflicts.size());
    return text;
}

QList<BibEntry> mergeEntries(const QMap<QString, BibEntry>& base,
                             const QList<BibEntry>& disk,
                             const QList<BibEntry>& local,
                             MergeReport* report) {
    MergeReport local_report;
    MergeReport& rep = report ? *report : local_report;
    rep = MergeReport();

    const QMap<QString, BibEntry> diskMap = toMap(disk);
    const QMap<QString, BibEntry> localMap = toMap(local);

    QList<BibEntry> result;
    QSet<QString> handled;

    // 1) 以本地条目为主干遍历，逐一与 base / disk 对照。
    for (auto it = localMap.constBegin(); it != localMap.constEnd(); ++it) {
        const QString key = it.key();
        const BibEntry& localEntry = it.value();
        handled.insert(key);

        const bool inBase = base.contains(key);
        const bool inDisk = diskMap.contains(key);
        const QString localSig = entrySignature(localEntry);
        const QString baseSig = inBase ? entrySignature(base.value(key)) : QString();
        const QString diskSig = inDisk ? entrySignature(diskMap.value(key)) : QString();

        const bool localChanged = !inBase || localSig != baseSig;
        const bool diskChanged = inBase ? (diskSig != baseSig) : inDisk;

        if (!inBase) {
            // 本地新增。
            if (inDisk && diskSig != localSig) {
                rep.conflicts << SyncConflict{ConflictKind::KeyCollision, key,
                    QStringLiteral("本地新增的引用键在磁盘上已存在且内容不同")};
                result << localEntry;   // 保留本地，不覆盖磁盘上的既有条目
                ++rep.kept;
            } else {
                result << localEntry;
                ++rep.kept;
            }
            continue;
        }

        if (!inDisk) {
            // 磁盘上没了。
            if (localChanged) {
                rep.conflicts << SyncConflict{ConflictKind::DeletedExternally, key,
                    QStringLiteral("本地已修改，但磁盘上的条目被外部删除")};
                result << localEntry;
                ++rep.kept;
            } else {
                ++rep.removed;   // 跟随外部删除
            }
            continue;
        }

        // base / disk / local 三方都在。
        if (!diskChanged) {
            result << localEntry;   // 磁盘没动，保留本地（可能是本地改动或未改动）
            if (localChanged) ++rep.kept;
            continue;
        }
        if (!localChanged) {
            result << diskMap.value(key);   // 只有外部改了，采用外部
            ++rep.updated;
            continue;
        }
        if (localSig == diskSig) {
            result << localEntry;   // 两边改成了同一个样子
            ++rep.kept;
            continue;
        }
        rep.conflicts << SyncConflict{ConflictKind::BothModified, key,
            QStringLiteral("本地与磁盘都修改了该条目")};
        result << localEntry;
        ++rep.kept;
    }

    // 2) 本地没有、但磁盘上有的条目：外部新增，或本地删除。
    for (auto it = diskMap.constBegin(); it != diskMap.constEnd(); ++it) {
        const QString key = it.key();
        if (handled.contains(key)) continue;

        const bool inBase = base.contains(key);
        if (!inBase) {
            result << it.value();   // 外部新增
            ++rep.added;
            continue;
        }
        const QString baseSig = entrySignature(base.value(key));
        const QString diskSig = entrySignature(it.value());
        if (diskSig == baseSig) {
            ++rep.removed;   // 本地删除、磁盘未动 → 跟随本地删除
        } else {
            rep.conflicts << SyncConflict{ConflictKind::DeletedLocally, key,
                QStringLiteral("本地已删除，但磁盘上的条目被外部修改")};
            result << it.value();   // 保留外部修改，避免丢失他人工作
            ++rep.kept;
        }
    }

    // 3) base 里有、local 与 disk 都没有 → 两边都删了，无需处理。

    return result;
}

} // namespace PaperStudio::Bib
