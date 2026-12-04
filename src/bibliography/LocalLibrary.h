#pragma once

#include "BibEntry.h"
#include "LibraryGroups.h"

#include <QList>
#include <QMap>
#include <QString>

namespace PaperStudio::Bib {

struct AddOutcome {
    BibEntry entry;
    QString action;        // added / merged / duplicate
    QString matchedKey;
    QString reason;
};

struct LibraryState {
    QList<BibEntry> entries;
    QStringList issues;
};

/** 本地文献库：.bib 为真源 + 旁车 meta + 去重 + 搜索。 */
class LocalLibrary {
public:
    explicit LocalLibrary(QString bibPath, QString metaPath = {});

    LibraryState load();
    /** 切换活动库路径并重新载入（项目库隔离用）。 */
    LibraryState setPaths(QString bibPath, QString metaPath = {});
    void save() const;

    AddOutcome add(const BibEntry& entry, bool dedup = true);
    BibEntry* get(const QString& key);
    const BibEntry* get(const QString& key) const;
    /** 默认排除回收站条目。 */
    QList<BibEntry> all() const;
    /** 含回收站条目的完整列表。 */
    QList<BibEntry> allIncludingTrashed() const;
    QList<BibEntry> trashedEntries() const;
    QList<BibEntry> search(const QString& query, int limit = 20) const;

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

    LibraryGroups& groups() { return m_groups; }
    const LibraryGroups& groups() const { return m_groups; }
    void setGroups(const LibraryGroups& groups) { m_groups = groups; }

    QString bibPath() const { return m_bibPath; }
    QString metaPath() const { return m_metaPath; }

private:
    void indexAdd(const BibEntry& entry);
    QPair<BibEntry*, QString> findDuplicate(const BibEntry& entry) const;
    static void merge(BibEntry* target, const BibEntry& incoming);
    static double similarity(const QString& a, const QString& b);

    QString m_bibPath;
    QString m_metaPath;
    QMap<QString, BibEntry> m_byKey;
    QMap<QString, QString> m_byFingerprint;
    QMap<QString, QJsonObject> m_meta;
    LibraryGroups m_groups;
};

} // namespace PaperStudio::Bib
