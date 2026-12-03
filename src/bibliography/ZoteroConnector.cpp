#include "ZoteroConnector.h"

#include "BibParser.h"

#include <QFile>
#include <QMap>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace PaperStudio::Bib {

namespace {
const QMap<QString, QString>& fieldMap() {
    static const QMap<QString, QString> m = {
        {QStringLiteral("title"), QStringLiteral("title")},
        {QStringLiteral("date"), QStringLiteral("year")},
        {QStringLiteral("publicationTitle"), QStringLiteral("journal")},
        {QStringLiteral("bookTitle"), QStringLiteral("booktitle")},
        {QStringLiteral("volume"), QStringLiteral("volume")},
        {QStringLiteral("issue"), QStringLiteral("number")},
        {QStringLiteral("pages"), QStringLiteral("pages")},
        {QStringLiteral("DOI"), QStringLiteral("doi")},
        {QStringLiteral("url"), QStringLiteral("url")},
        {QStringLiteral("publisher"), QStringLiteral("publisher")},
        {QStringLiteral("abstractNote"), QStringLiteral("abstract")},
        {QStringLiteral("keywords"), QStringLiteral("keywords")},
        {QStringLiteral("ISSN"), QStringLiteral("issn")},
        {QStringLiteral("ISBN"), QStringLiteral("isbn")},
        {QStringLiteral("extra"), QStringLiteral("note")},
        {QStringLiteral("university"), QStringLiteral("school")},
        {QStringLiteral("institution"), QStringLiteral("institution")},
        {QStringLiteral("place"), QStringLiteral("address")},
    };
    return m;
}

QString bibType(const QString& zoteroType) {
    if (zoteroType == QStringLiteral("journalArticle")) return QStringLiteral("article");
    if (zoteroType == QStringLiteral("book")) return QStringLiteral("book");
    if (zoteroType == QStringLiteral("bookSection")) return QStringLiteral("incollection");
    if (zoteroType == QStringLiteral("conferencePaper")) return QStringLiteral("inproceedings");
    if (zoteroType == QStringLiteral("thesis")) return QStringLiteral("phdthesis");
    if (zoteroType == QStringLiteral("report")) return QStringLiteral("techreport");
    return QStringLiteral("misc");
}

bool tableExists(const QSqlDatabase& db, const QString& name) {
    return db.tables().contains(name);
}

QStringList creatorNames(const QSqlDatabase& db, int itemId) {
    QStringList names;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT c.firstName, c.lastName FROM itemCreators ic "
                             "JOIN creators c ON c.creatorID=ic.creatorID "
                             "WHERE ic.itemID=? ORDER BY ic.orderIndex"));
    q.addBindValue(itemId);
    if (q.exec()) {
        while (q.next()) {
            const QString full = (q.value(1).toString() + QStringLiteral(" ") + q.value(0).toString()).trimmed();
            if (!full.isEmpty()) names << full;
        }
    }
    if (names.isEmpty() && tableExists(db, QStringLiteral("creatorData"))) {
        QSqlQuery q2(db);
        q2.prepare(QStringLiteral("SELECT cd.firstName, cd.lastName FROM itemCreators ic "
                                  "JOIN itemCreatorData icd ON icd.itemCreatorID=ic.itemCreatorID "
                                  "JOIN creatorData cd ON cd.creatorDataID=icd.creatorDataID "
                                  "WHERE ic.itemID=? ORDER BY ic.orderIndex"));
        q2.addBindValue(itemId);
        if (q2.exec()) {
            while (q2.next()) {
                const QString full = (q2.value(1).toString() + QStringLiteral(" ") + q2.value(0).toString()).trimmed();
                if (!full.isEmpty()) names << full;
            }
        }
    }
    return names;
}
} // namespace

QList<BibEntry> importBbtBib(const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return {};
    }
    const ParseResult parsed = parseBib(QString::fromUtf8(f.readAll()));
    QList<BibEntry> out = parsed.entries;
    for (BibEntry& e : out) {
        e.source = QStringLiteral("zotero");
        const QString bbtKey = e.get(QStringLiteral("citationkey"));
        if (!bbtKey.isEmpty()) e.extra.insert(QStringLiteral("bbtKey"), bbtKey);
    }
    if (error) error->clear();
    return out;
}

QList<BibEntry> importZoteroSqlite(const QString& dbPath, QString* error, int limit) {
    QList<BibEntry> out;
    const QString connName = QStringLiteral("zotero-readonly-")
                             + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connName);
    db.setDatabaseName(dbPath);
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    if (!db.open()) {
        if (error) *error = db.lastError().text();
        QSqlDatabase::removeDatabase(connName);
        return out;
    }
    QMap<int, QString> fieldNames;
    QSqlQuery qf(db);
    if (qf.exec(QStringLiteral("SELECT fieldID, fieldName FROM fields"))) {
        while (qf.next()) fieldNames.insert(qf.value(0).toInt(), qf.value(1).toString());
    }
    QMap<int, QString> typeNames;
    if (tableExists(db, QStringLiteral("itemTypes"))) {
        QSqlQuery qt(db);
        if (qt.exec(QStringLiteral("SELECT itemTypeID, typeName FROM itemTypes"))) {
            while (qt.next()) typeNames.insert(qt.value(0).toInt(), qt.value(1).toString());
        }
    }
    QMap<int, QMap<QString, QString>> data;
    QSqlQuery qd(db);
    if (qd.exec(QStringLiteral("SELECT itemID, fieldID, valueID FROM itemData"))) {
        while (qd.next()) {
            const int itemId = qd.value(0).toInt();
            const QString fname = fieldNames.value(qd.value(1).toInt());
            if (fname.isEmpty()) continue;
            QSqlQuery qv(db);
            qv.prepare(QStringLiteral("SELECT value FROM itemDataValues WHERE valueID=?"));
            qv.addBindValue(qd.value(2));
            if (qv.exec() && qv.next()) data[itemId].insert(fname, qv.value(0).toString());
        }
    }
    QString sql = QStringLiteral(
        "SELECT i.itemID, i.key, i.itemTypeID FROM items i "
        "WHERE i.itemID NOT IN (SELECT itemID FROM deletedItems) ORDER BY i.itemID");
    if (limit > 0) sql += QStringLiteral(" LIMIT %1").arg(limit);
    QSqlQuery qi(db);
    if (qi.exec(sql)) {
        while (qi.next()) {
            const int itemId = qi.value(0).toInt();
            const QMap<QString, QString> zfields = data.value(itemId);
            const QString title = zfields.value(QStringLiteral("title"));
            if (title.isEmpty()) continue;
            QMap<QString, QString> fields;
            fields.insert(QStringLiteral("title"), title);
            for (auto it = fieldMap().constBegin(); it != fieldMap().constEnd(); ++it) {
                const QString value = zfields.value(it.key());
                if (value.isEmpty()) continue;
                fields.insert(it.value(), it.key() == QStringLiteral("date") ? value.left(4) : value);
            }
            const QStringList creators = creatorNames(db, itemId);
            if (!creators.isEmpty()) fields.insert(QStringLiteral("author"), creators.join(QStringLiteral(" and ")));
            const QString type = bibType(typeNames.value(qi.value(2).toInt(), QStringLiteral("journalArticle")));
            const QString key = QStringLiteral("zotero") + qi.value(1).toString();
            fields.insert(QStringLiteral("type"), type);
            fields.insert(QStringLiteral("key"), key);
            BibEntry entry;
            entry.type = type;
            entry.key = key;
            entry.fields = fields;
            entry.source = QStringLiteral("zotero");
            entry.uid = qi.value(1).toString();
            entry.libraryId = QStringLiteral("zotero");
            out << entry;
        }
    }
    if (error) error->clear();
    db.close();
    QSqlDatabase::removeDatabase(connName);
    return out;
}

} // namespace PaperStudio::Bib
