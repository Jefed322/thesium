#pragma once

#include "BibEntry.h"
#include "BibSync.h"
#include "LibraryGroups.h"
#include "LibraryQuery.h"
#include "SmartGroup.h"

#include <QList>
#include <QMap>
#include <QString>

namespace PaperStudio::Bib {

/** 同名引用键的处理策略。 */
enum class KeyConflict {
    Overwrite,  // 旧行为：直接覆盖（会丢数据，仅供显式指定）
    Rename,     // 自动追加后缀，保留两条
    Reject      // 拒绝入库，原条目不动
};

struct AddOutcome {
    BibEntry entry;
    QString action;        // added / merged / duplicate / renamed / rejected
    QString matchedKey;
    QString reason;
};

struct LibraryState {
    QList<BibEntry> entries;
    QStringList issues;
    /** 致命错误（无权限、被占用、编码损坏等）；为空表示载入成功。 */
    QString error;
    /** .bib 文件不存在——这是正常的空库，不是错误。 */
    bool fileMissing = false;

    bool ok() const { return error.isEmpty(); }
};

/** 本地文献库：.bib 为真源 + 旁车 meta + 去重 + 搜索。 */
class LocalLibrary {
public:
    explicit LocalLibrary(QString bibPath, QString metaPath = {});

    LibraryState load();
    /** 切换活动库路径并重新载入（项目库隔离用）。 */
    LibraryState setPaths(QString bibPath, QString metaPath = {});
    /** 兼容旧调用点；失败信息走 lastSaveError()。 */
    void save() const;
    /** 带错误上报的保存：原子写入 + .bak 备份 + 刷新外部变更基线。 */
    bool saveChecked(QString* error = nullptr) const;
    QString lastSaveError() const { return m_lastSaveError; }

    AddOutcome add(const BibEntry& entry, bool dedup = true,
                   KeyConflict policy = KeyConflict::Rename);
    BibEntry* get(const QString& key);
    const BibEntry* get(const QString& key) const;
    /** 默认排除回收站条目。 */
    QList<BibEntry> all() const;
    /** 含回收站条目的完整列表。 */
    QList<BibEntry> allIncludingTrashed() const;
    QList<BibEntry> trashedEntries() const;
    /** 简单全文检索（保留旧接口，内部走 LibraryQuery）。 */
    QList<BibEntry> search(const QString& query, int limit = 20) const;
    /** 结构化检索与筛选。 */
    QList<BibEntry> query(const LibraryQuery& q) const;

    // ---- v6.1.0 CRUD（改内存，调用方需显式 save()）----
    /** 删除：toTrash=true 时移入回收站，否则永久删除。 */
    bool remove(const QString& key, bool toTrash = true);
    bool restore(const QString& key);
    bool purge(const QString& key);
    bool update(const QString& key, const BibEntry& entry);
    /** 重命名引用键，同步更新指纹索引与 meta。 */
    bool renameKey(const QString& oldKey, const QString& newKey, QString* error = nullptr);
    int batchUpdate(const QList<QPair<QString, BibEntry>>& updates);
    bool attachPdf(const QString& key, const QString& pdfPath);
    bool setGroup(const QString& key, const QString& groupId);
    bool setRating(const QString& key, int rating);
    bool setRead(const QString& key, bool read);
    bool setNotes(const QString& key, const QString& notes);
    bool setTags(const QString& key, const QStringList& tags);
    bool addTag(const QString& key, const QString& tag);
    bool removeTag(const QString& key, const QString& tag);

    LibraryGroups& groups() { return m_groups; }
    const LibraryGroups& groups() const { return m_groups; }
    void setGroups(const LibraryGroups& groups) { m_groups = groups; }

    SmartGroupSet& smartGroups() { return m_smartGroups; }
    const SmartGroupSet& smartGroups() const { return m_smartGroups; }
    void setSmartGroups(const SmartGroupSet& groups) { m_smartGroups = groups; }

    QString bibPath() const { return m_bibPath; }
    QString metaPath() const { return m_metaPath; }

    // ---- 外部修改检测与合并 ----
    /** 载入/保存时记录的磁盘指纹。 */
    FileStamp baseStamp() const { return m_baseStamp; }
    /** .bib 相对基线是否被外部改动。 */
    ExternalChange externalChange() const;
    bool hasExternalChange() const { return externalChange() != ExternalChange::None; }
    /**
     * 重新读取磁盘并与内存做三方合并；冲突条目保留内存版本并记入报告。
     * 合并后内存即最新，但**不会自动写盘**——由调用方决定是否 save()。
     */
    MergeReport mergeExternal(QString* error = nullptr);

    /** 全库体检：逐条校验并汇总为 (引用键, 摘要)。 */
    QList<QPair<QString, QString>> validateAll(bool checkFiles = false) const;

private:
    void indexAdd(const BibEntry& entry);
    void reindex();
    void captureBase() const;
    QPair<BibEntry*, QString> findDuplicate(const BibEntry& entry) const;
    static void merge(BibEntry* target, const BibEntry& incoming);
    static double similarity(const QString& a, const QString& b);
    static QString uniqueKey(const QString& wanted, const QMap<QString, BibEntry>& existing);

    QString m_bibPath;
    QString m_metaPath;
    QMap<QString, BibEntry> m_byKey;
    QMap<QString, QString> m_byFingerprint;
    QMap<QString, QJsonObject> m_meta;
    LibraryGroups m_groups;
    SmartGroupSet m_smartGroups;

    mutable QMap<QString, BibEntry> m_base;
    mutable FileStamp m_baseStamp;
    mutable QString m_lastSaveError;
};

} // namespace PaperStudio::Bib
