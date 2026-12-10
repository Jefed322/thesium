#pragma once

#include "BibEntry.h"

#include <QList>
#include <QMap>
#include <QString>

namespace PaperStudio::Bib {

/** 磁盘文件指纹：用于判断 .bib 是否被外部程序改动。 */
struct FileStamp {
    qint64 size = -1;
    qint64 mtimeMs = -1;
    QString sha256;

    bool valid() const { return size >= 0; }
    bool operator==(const FileStamp& o) const {
        return size == o.size && mtimeMs == o.mtimeMs && sha256 == o.sha256;
    }
    bool operator!=(const FileStamp& o) const { return !(*this == o); }
};

/** 读取文件指纹；文件不存在返回 invalid stamp。 */
FileStamp stampOf(const QString& path);

enum class ExternalChange {
    None,        // 磁盘与基线一致
    Modified,    // 内容变了
    Deleted,     // 基线存在，现在没了
    Unreadable,  // 存在但读不了（权限/占用）
    Unknown      // 基线无效，无法判断
};

QString externalChangeName(ExternalChange change);

/** 对比磁盘与基线。 */
ExternalChange detectExternalChange(const QString& path, const FileStamp& baseline);

enum class ConflictKind {
    BothModified,       // 内外都改了同一条
    KeyCollision,       // 本地新增的 key 在磁盘上已存在且内容不同
    DeletedExternally,  // 本地改过，但磁盘上被删了
    DeletedLocally      // 磁盘改过，但本地删了
};

QString conflictKindName(ConflictKind kind);

struct SyncConflict {
    ConflictKind kind = ConflictKind::BothModified;
    QString key;
    QString detail;
};

struct MergeReport {
    int added = 0;      // 外部新增并并入
    int updated = 0;    // 采用外部版本
    int removed = 0;    // 外部删除并跟随
    int kept = 0;       // 保留本地版本（无冲突）
    QList<SyncConflict> conflicts;

    bool clean() const { return conflicts.isEmpty(); }
    /** 面向用户的一句话摘要。 */
    QString summary() const;
};

/**
 * .bib 三方合并：以 base（上次载入/保存时的快照）为共同祖先，
 * 把 disk（当前磁盘）与 local（内存）合并成一份结果。
 *
 * 冲突不做任何猜测——冲突条目一律保留 local 版本并记入 report，
 * 由调用方决定提示用户、另存副本还是放弃内存改动。
 * 返回值是合并后的完整条目列表（含回收站条目）。
 */
QList<BibEntry> mergeEntries(const QMap<QString, BibEntry>& base,
                             const QList<BibEntry>& disk,
                             const QList<BibEntry>& local,
                             MergeReport* report = nullptr);

/** 条目内容签名（.bib 字段 + 旁车管理字段），用于判断"是否被改过"。 */
QString entrySignature(const BibEntry& entry);

} // namespace PaperStudio::Bib
