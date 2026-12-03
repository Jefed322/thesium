#include "BibEntry.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace PaperStudio::Bib {

QString normalizeText(const QString& value) {
    QString v = value.normalized(QString::NormalizationForm_KC);
    v.remove(QChar('{')).remove(QChar('}'));
    v = v.trimmed().toLower();
    v.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return v;
}

QString titleFingerprint(const QString& title, const QString& year) {
    QString t = normalizeText(title);
    t.remove(QRegularExpression(QStringLiteral("[^\\w\\x{4e00}-\\x{9fff}]+")));
    return year.isEmpty() ? t : t + QStringLiteral("|") + year;
}

QString doiNormalized(const QString& doi) {
    QString d = doi.trimmed().toLower();
    d.remove(QRegularExpression(QStringLiteral("^https?://(dx\\.)?doi\\.org/")));
    d.remove(QRegularExpression(QStringLiteral("\\s+")));
    return d;
}

QString BibEntry::get(const QString& name, const QString& fallback) const {
    const QString v = fields.value(name.toLower());
    return v.isEmpty() ? fallback : v;
}

QStringList BibEntry::authors() const {
    const QString raw = get(QStringLiteral("author"));
    if (raw.isEmpty()) return {};
    QString normalized = raw;
    normalized.replace(QRegularExpression(QStringLiteral("\\s+and\\s+|、|；|;")), QStringLiteral("|"));
    QStringList out;
    for (const QString& part : normalized.split('|')) {
        if (!part.trimmed().isEmpty()) out << part.trimmed();
    }
    return out;
}

QString BibEntry::fingerprint() const {
    const QString d = doi();
    return d.isEmpty() ? QStringLiteral("title:") + titleFingerprint(title(), year())
                       : QStringLiteral("doi:") + d;
}

QString BibEntry::toBib() const {
    QStringList lines;
    lines << QStringLiteral("@%1{%2,").arg(type.isEmpty() ? QStringLiteral("misc") : type, key);
    QStringList names = fields.keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString& name : names) {
        if (name == QStringLiteral("type") || name == QStringLiteral("key")) continue;
        lines << QStringLiteral("  %1 = {%2},").arg(name, fields.value(name));
    }
    lines << QStringLiteral("}");
    return lines.join('\n');
}

QString BibEntry::display() const {
    const QStringList a = authors();
    QString first=a.isEmpty()?QStringLiteral("未知作者"):a.first();
    if (a.size() > 1) first += QStringLiteral(" 等");
    QStringList bits { first, year(), title() };
    const QString journal = get(QStringLiteral("journal"));
    const QString book = get(QStringLiteral("booktitle"));
    if (!journal.isEmpty()) bits << journal;
    else if (!book.isEmpty()) bits << book;
    QStringList nonEmpty;
    for (const QString& b : bits) if (!b.isEmpty()) nonEmpty << b;
    return nonEmpty.join(QStringLiteral(" · "));
}

void BibEntry::applyMeta(const QJsonObject& meta) {
    uid = meta.value(QStringLiteral("uid")).toString();
    source = meta.value(QStringLiteral("source")).toString(QStringLiteral("local"));
    libraryId = meta.value(QStringLiteral("libraryId")).toString();
    pdfPath = meta.value(QStringLiteral("pdfPath")).toString();
    const QJsonArray tagsArr = meta.value(QStringLiteral("tags")).toArray();
    tags.clear();
    for (const QJsonValue& v : tagsArr) tags << v.toString();
    const QJsonObject extraObj = meta.value(QStringLiteral("extra")).toObject();
    extra.clear();
    for (auto it = extraObj.constBegin(); it != extraObj.constEnd(); ++it) {
        extra.insert(it.key(), it.value().toString());
    }
}

QJsonObject BibEntry::toMeta() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("uid"), uid);
    obj.insert(QStringLiteral("source"), source);
    obj.insert(QStringLiteral("libraryId"), libraryId);
    obj.insert(QStringLiteral("pdfPath"), pdfPath);
    QJsonArray tagsArr;
    for (const QString& t : tags) tagsArr.append(t);
    obj.insert(QStringLiteral("tags"), tagsArr);
    QJsonObject extraObj;
    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it) {
        extraObj.insert(it.key(), it.value());
    }
    obj.insert(QStringLiteral("extra"), extraObj);
    return obj;
}

} // namespace PaperStudio::Bib
