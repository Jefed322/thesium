#pragma once

#include "BibEntry.h"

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
    QList<BibEntry> all() const;
    QList<BibEntry> search(const QString& query, int limit = 20) const;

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
};

} // namespace PaperStudio::Bib
