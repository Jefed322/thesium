#pragma once

#include "../BibEntry.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PaperStudio::Bib::csl {

/** BibEntry 与 CSL-JSON（citeproc 输入格式）之间的双向映射。 */
class CslJsonMapper {
public:
    static QJsonObject toJson(const BibEntry& entry);
    static QJsonArray toJsonArray(const QVector<BibEntry>& entries);
    static BibEntry fromJson(const QJsonObject& object);
    static QVector<BibEntry> fromJsonArray(const QJsonArray& array);

    static QJsonArray authorsToJson(const QStringList& authors);
    static QStringList authorsFromJson(const QJsonArray& array);

    static QString toCslType(const QString& bibType);
    static QString fromCslType(const QString& cslType);

    /** 去掉 BibTeX 保护花括号并压缩空白，不改动大小写。 */
    static QString plainText(const QString& value);

private:
    static QString stringValue(const QJsonValue& value);
    static QStringList editorsFromEntry(const BibEntry& entry);
    static QString makeKey(const QString& author, const QString& year, const QString& title);
};

} // namespace PaperStudio::Bib::csl
