#include "CslJsonMapper.h"

#include <QJsonValue>
#include <QRegularExpression>

namespace PaperStudio::Bib::csl {

namespace {

bool isEtAl(const QString& name) {
    const QString value = name.trimmed().toLower();
    return value == QStringLiteral("et al") || value == QStringLiteral("et al.") ||
           value == QStringLiteral("et-al") || value == QStringLiteral("etal") ||
           value == QStringLiteral("等");
}

} // namespace

QString CslJsonMapper::plainText(const QString& value) {
    QString result = value;
    result.remove(QChar('{'));
    result.remove(QChar('}'));
    return result.simplified();
}

QString CslJsonMapper::stringValue(const QJsonValue& value) {
    if (value.isString()) return value.toString();
    if (value.isArray()) {
        QStringList parts;
        const QJsonArray array = value.toArray();
        for (const QJsonValue& item : array) {
            if (item.isString()) parts << item.toString();
        }
        return parts.join(QStringLiteral(" "));
    }
    return QString();
}

QString CslJsonMapper::toCslType(const QString& bibType) {
    const QString type = bibType.trimmed().toLower();
    if (type == QStringLiteral("article")) return QStringLiteral("article-journal");
    if (type == QStringLiteral("inproceedings") || type == QStringLiteral("conference")) {
        return QStringLiteral("paper-conference");
    }
    if (type == QStringLiteral("book")) return QStringLiteral("book");
    if (type == QStringLiteral("incollection")) return QStringLiteral("chapter");
    if (type == QStringLiteral("thesis") || type == QStringLiteral("phdthesis") ||
        type == QStringLiteral("mastersthesis")) return QStringLiteral("thesis");
    if (type == QStringLiteral("techreport")) return QStringLiteral("report");
    if (type == QStringLiteral("manual")) return QStringLiteral("book");
    return QStringLiteral("document");
}

QString CslJsonMapper::fromCslType(const QString& cslType) {
    const QString type = cslType.trimmed().toLower();
    if (type == QStringLiteral("article-journal")) return QStringLiteral("article");
    if (type == QStringLiteral("paper-conference") || type == QStringLiteral("conference-paper")) {
        return QStringLiteral("inproceedings");
    }
    if (type == QStringLiteral("book")) return QStringLiteral("book");
    if (type == QStringLiteral("chapter")) return QStringLiteral("incollection");
    if (type == QStringLiteral("thesis")) return QStringLiteral("thesis");
    if (type == QStringLiteral("report")) return QStringLiteral("techreport");
    return QStringLiteral("misc");
}

QJsonArray CslJsonMapper::authorsToJson(const QStringList& authors) {
    QJsonArray result;
    for (const QString& author : authors) {
        const QString name = plainText(author);
        if (name.isEmpty()) continue;
        QJsonObject person;
        if (isEtAl(name)) {
            // CSL uses the reserved literal "et-al"; citeproc truncates on render.
            person.insert(QStringLiteral("literal"), QStringLiteral("et-al"));
        } else {
            const int comma = name.indexOf(QChar(','));
            if (comma > 0) {
                person.insert(QStringLiteral("family"), name.left(comma).trimmed());
                const QString given = name.mid(comma + 1).trimmed();
                if (!given.isEmpty()) person.insert(QStringLiteral("given"), given);
            } else {
                const int space = name.lastIndexOf(QChar(' '));
                if (space > 0) {
                    person.insert(QStringLiteral("given"), name.left(space).trimmed());
                    person.insert(QStringLiteral("family"), name.mid(space + 1).trimmed());
                } else {
                    // Single-token names (typical Chinese names) stay literal.
                    person.insert(QStringLiteral("literal"), name);
                }
            }
        }
        result.append(person);
    }
    return result;
}

QStringList CslJsonMapper::authorsFromJson(const QJsonArray& array) {
    QStringList result;
    for (const QJsonValue& value : array) {
        if (value.isString()) {
            result << value.toString();
            continue;
        }
        const QJsonObject person = value.toObject();
        if (person.isEmpty()) continue;
        const QString literal = person.value(QStringLiteral("literal")).toString();
        if (literal == QStringLiteral("et-al")) {
            result << QStringLiteral("et al.");
            continue;
        }
        const QString family = person.value(QStringLiteral("family")).toString();
        const QString given = person.value(QStringLiteral("given")).toString();
        if (!family.isEmpty() && !given.isEmpty()) {
            result << family + QStringLiteral(", ") + given;
        } else if (!family.isEmpty()) {
            result << family;
        } else if (!given.isEmpty()) {
            result << given;
        } else if (!literal.isEmpty()) {
            result << literal;
        }
    }
    return result;
}

QJsonObject CslJsonMapper::toJson(const BibEntry& entry) {
    QJsonObject item;
    item.insert(QStringLiteral("id"), entry.key);
    item.insert(QStringLiteral("type"), toCslType(entry.type));
    const QString title = plainText(entry.title());
    if (!title.isEmpty()) item.insert(QStringLiteral("title"), title);

    const QJsonArray authors = authorsToJson(entry.authors());
    if (!authors.isEmpty()) item.insert(QStringLiteral("author"), authors);

    const QString rawDate = entry.year().isEmpty() ? entry.get(QStringLiteral("date")) : entry.year();
    bool converted = false;
    const int year = rawDate.toInt(&converted);
    if (converted) {
        QJsonArray parts;
        parts.append(year);
        QJsonArray dateParts;
        dateParts.append(parts);
        QJsonObject issued;
        issued.insert(QStringLiteral("date-parts"), dateParts);
        item.insert(QStringLiteral("issued"), issued);
    } else if (!rawDate.isEmpty()) {
        QJsonObject issued;
        issued.insert(QStringLiteral("raw"), rawDate);
        item.insert(QStringLiteral("issued"), issued);
    }

    const QString journal = plainText(entry.get(QStringLiteral("journal")));
    const QString booktitle = plainText(entry.get(QStringLiteral("booktitle")));
    if (!journal.isEmpty()) {
        item.insert(QStringLiteral("container-title"), journal);
    } else if (!booktitle.isEmpty()) {
        item.insert(QStringLiteral("container-title"), booktitle);
    }
    const QString volume = plainText(entry.get(QStringLiteral("volume")));
    const QString issue = plainText(entry.get(QStringLiteral("number")));
    const QString page = plainText(entry.get(QStringLiteral("pages")));
    if (!volume.isEmpty()) item.insert(QStringLiteral("volume"), volume);
    if (!issue.isEmpty()) item.insert(QStringLiteral("issue"), issue);
    if (!page.isEmpty()) item.insert(QStringLiteral("page"), page);

    const QString doi = entry.doi();
    if (!doi.isEmpty()) item.insert(QStringLiteral("DOI"), doi);
    const QString url = plainText(entry.get(QStringLiteral("url")));
    if (!url.isEmpty()) item.insert(QStringLiteral("URL"), url);
    const QString abstract = plainText(entry.get(QStringLiteral("abstract")));
    if (!abstract.isEmpty()) item.insert(QStringLiteral("abstract"), abstract);
    const QString note = plainText(entry.get(QStringLiteral("note")));
    if (!note.isEmpty()) item.insert(QStringLiteral("note"), note);
    const QString keywords = plainText(entry.get(QStringLiteral("keywords")));
    if (!keywords.isEmpty()) item.insert(QStringLiteral("keyword"), keywords);
    const QString publisher = plainText(entry.get(QStringLiteral("publisher")));
    if (!publisher.isEmpty()) item.insert(QStringLiteral("publisher"), publisher);
    const QStringList editors = editorsFromEntry(entry);
    if (!editors.isEmpty()) item.insert(QStringLiteral("editor"), authorsToJson(editors));
    return item;
}

QStringList CslJsonMapper::editorsFromEntry(const BibEntry& entry) {
    const QString raw = entry.get(QStringLiteral("editor"));
    if (raw.isEmpty()) return {};
    QString normalized = raw;
    normalized.replace(QRegularExpression(QStringLiteral("\\s+and\\s+|、|;")), QStringLiteral("|"));
    QStringList result;
    for (const QString& part : normalized.split('|')) {
        if (!part.trimmed().isEmpty()) result << part.trimmed();
    }
    return result;
}

QJsonArray CslJsonMapper::toJsonArray(const QVector<BibEntry>& entries) {
    QJsonArray result;
    for (const BibEntry& entry : entries) result.append(toJson(entry));
    return result;
}

QString CslJsonMapper::makeKey(const QString& author, const QString& year, const QString& title) {
    QString base = author;
    base.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")));
    base = base.toLower();
    if (base.isEmpty()) base = QStringLiteral("item");
    QString result = base + year;
    const QString firstWord = title.split(QRegularExpression(QStringLiteral("\\s+")),
                                          Qt::SkipEmptyParts).value(0);
    QString word = firstWord;
    word.remove(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")));
    if (!word.isEmpty()) result += word.toLower();
    return result;
}

BibEntry CslJsonMapper::fromJson(const QJsonObject& object) {
    BibEntry entry;
    const QString id = object.value(QStringLiteral("id")).toString();
    entry.type = fromCslType(object.value(QStringLiteral("type")).toString());

    const QString title = stringValue(object.value(QStringLiteral("title")));
    entry.fields.insert(QStringLiteral("title"), title);
    const QStringList authors = authorsFromJson(object.value(QStringLiteral("author")).toArray());
    if (!authors.isEmpty()) {
        entry.fields.insert(QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
    }

    const QJsonObject issued = object.value(QStringLiteral("issued")).toObject();
    QString date = issued.value(QStringLiteral("raw")).toString();
    const QJsonArray outer = issued.value(QStringLiteral("date-parts")).toArray();
    if (!outer.isEmpty()) {
        const QJsonArray parts = outer.at(0).toArray();
        QStringList pieces;
        for (int i = 0; i < parts.size() && i < 3; ++i) {
            const int value = parts.at(i).toInt();
            pieces << (i == 0 ? QString::number(value)
                              : QStringLiteral("%1").arg(value, 2, 10, QChar('0')));
        }
        if (!pieces.isEmpty()) date = pieces.join(QStringLiteral("-"));
    }
    if (!date.isEmpty()) entry.fields.insert(QStringLiteral("date"), date);
    const QString year = date.left(4);
    if (year.size() == 4) entry.fields.insert(QStringLiteral("year"), year);

    const QString container = stringValue(object.value(QStringLiteral("container-title")));
    if (!container.isEmpty()) {
        entry.fields.insert(entry.type == QStringLiteral("article")
                                ? QStringLiteral("journal")
                                : QStringLiteral("booktitle"), container);
    }
    const QString volume = stringValue(object.value(QStringLiteral("volume")));
    const QString issue = stringValue(object.value(QStringLiteral("issue")));
    const QString page = !object.value(QStringLiteral("page")).toString().isEmpty()
                             ? stringValue(object.value(QStringLiteral("page")))
                             : stringValue(object.value(QStringLiteral("pages")));
    const QString doi = stringValue(object.value(QStringLiteral("DOI")));
    const QString url = stringValue(object.value(QStringLiteral("URL")));
    const QString abstract = stringValue(object.value(QStringLiteral("abstract")));
    const QString note = stringValue(object.value(QStringLiteral("note")));
    const QString keywords = stringValue(object.value(QStringLiteral("keyword")));
    const QString publisher = stringValue(object.value(QStringLiteral("publisher")));
    if (!volume.isEmpty()) entry.fields.insert(QStringLiteral("volume"), volume);
    if (!issue.isEmpty()) entry.fields.insert(QStringLiteral("number"), issue);
    if (!page.isEmpty()) entry.fields.insert(QStringLiteral("pages"), page);
    if (!doi.isEmpty()) entry.fields.insert(QStringLiteral("doi"), doi);
    if (!url.isEmpty()) entry.fields.insert(QStringLiteral("url"), url);
    if (!abstract.isEmpty()) entry.fields.insert(QStringLiteral("abstract"), abstract);
    if (!note.isEmpty()) entry.fields.insert(QStringLiteral("note"), note);
    if (!keywords.isEmpty()) entry.fields.insert(QStringLiteral("keywords"), keywords);
    if (!publisher.isEmpty()) entry.fields.insert(QStringLiteral("publisher"), publisher);
    const QStringList editors = authorsFromJson(object.value(QStringLiteral("editor")).toArray());
    if (!editors.isEmpty()) {
        entry.fields.insert(QStringLiteral("editor"), editors.join(QStringLiteral(" and ")));
    }

    entry.key = id.isEmpty()
                    ? makeKey(authors.value(0), year, title)
                    : id;
    entry.source = QStringLiteral("csl");
    return entry;
}

QVector<BibEntry> CslJsonMapper::fromJsonArray(const QJsonArray& array) {
    QVector<BibEntry> result;
    for (const QJsonValue& value : array) {
        if (value.isObject()) result.append(fromJson(value.toObject()));
    }
    return result;
}

} // namespace PaperStudio::Bib::csl
