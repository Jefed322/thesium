#include "CitationFormatter.h"

#include <QList>
#include <QRegularExpression>
#include <QStringList>

namespace PaperStudio::Bib {

namespace {

struct Person { QString family; QString given; };

QString clean(QString text) {
    text.remove(QLatin1Char('{'));
    text.remove(QLatin1Char('}'));
    text.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return text.trimmed();
}

Person parsePerson(const QString& raw) {
    Person p;
    const QString value = clean(raw);
    const int comma = value.indexOf(QLatin1Char(','));
    if (comma >= 0) {
        p.family = value.left(comma).trimmed();
        p.given = value.mid(comma + 1).trimmed();
    } else {
        const QStringList parts = value.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (!parts.isEmpty()) {
            p.family = parts.last();
            p.given = parts.mid(0, parts.size() - 1).join(QLatin1Char(' '));
        }
    }
    return p;
}

QString initials(const QString& given) {
    QString out;
    for (const QString& part : given.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        for (const QString& piece : part.split(QLatin1Char('-'), Qt::SkipEmptyParts)) {
            if (!piece.isEmpty()) out += piece.at(0).toUpper() + QStringLiteral(".");
        }
    }
    return out;
}

QString compactInitials(const QString& given) {
    QString out;
    for (const QString& part : given.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        if (!part.isEmpty()) out += part.at(0).toUpper();
    }
    return out;
}

QString authorList(const QList<Person>& people, const QString& style, int maxCount,
                   const FormatOptions& options);

QString authorList(const QList<Person>& people, const QString& style, int maxCount) {
    return authorList(people, style, maxCount, FormatOptions());
}

QString authorList(const QList<Person>& people, const QString& style, int maxCount,
                   const FormatOptions& options) {
    if (people.isEmpty()) return style == QStringLiteral("gbt7714") ? QStringLiteral("佚名")
                                                                    : QStringLiteral("Anonymous");
    QStringList list;
    const int count = qMin(maxCount, people.size());
    for (int i = 0; i < count; ++i) {
        const Person& p = people.at(i);
        if (style == QStringLiteral("apa") || style == QStringLiteral("chicago") ||
            style == QStringLiteral("harvard") || style == QStringLiteral("acs") ||
            style == QStringLiteral("elsevier") || style == QStringLiteral("springer")) {
            list << QStringLiteral("%1, %2").arg(p.family, initials(p.given));
        } else if (style == QStringLiteral("ieee")) {
            list << QStringLiteral("%1 %2").arg(initials(p.given), p.family).trimmed();
        } else if (style == QStringLiteral("vancouver") || style == QStringLiteral("ama") ||
                   style == QStringLiteral("cse")) {
            list << QStringLiteral("%1 %2").arg(p.family, compactInitials(p.given)).trimmed();
        } else if (style == QStringLiteral("mla")) {
            list << (i == 0 ? QStringLiteral("%1, %2").arg(p.family, p.given).trimmed()
                            : QStringLiteral("%1 %2").arg(p.given, p.family).trimmed());
        } else if (style == QStringLiteral("nature") || style == QStringLiteral("science") ||
                   style == QStringLiteral("cell")) {
            list << QStringLiteral("%1, %2").arg(p.family, initials(p.given));
        } else {
            list << (p.given.isEmpty() ? p.family : QStringLiteral("%1 %2").arg(p.family, p.given));
        }
    }
    if (style == QStringLiteral("apa")) {
        if (list.size() == 1) return list.first();
        return list.mid(0, list.size() - 1).join(QStringLiteral(", ")) +
               QStringLiteral(", & ") + list.last();
    }
    if (style == QStringLiteral("mla")) {
        QString s = list.first();
        if (list.size() > 1) s += QStringLiteral(", and ") + list.at(1);
        if (people.size() > 2) s += QStringLiteral(", et al.");
        return s;
    }
    QString s = list.join(style == QStringLiteral("ieee") ? QStringLiteral(", ")
                                                         : QStringLiteral("; "));
    if (people.size() > count) {
        if (style == QStringLiteral("gbt7714")) {
            s += QStringLiteral(", ") + (options.gbtEtAl.isEmpty() ? QStringLiteral("等")
                                                                   : options.gbtEtAl);
        } else {
            s += (style == QStringLiteral("vancouver") || style == QStringLiteral("ama") ||
                  style == QStringLiteral("cse")) ? QStringLiteral(", et al")
                                                 : QStringLiteral(", et al.");
        }
    }
    return s;
}

QString mark(const QString& type) {
    const QString t = type.toLower();
    if (t == QStringLiteral("article")) return QStringLiteral("[J]");
    if (t == QStringLiteral("book") || t == QStringLiteral("inbook")) return QStringLiteral("[M]");
    if (t == QStringLiteral("inproceedings") || t == QStringLiteral("conference"))
        return QStringLiteral("[C]");
    if (t == QStringLiteral("phdthesis") || t == QStringLiteral("mastersthesis"))
        return QStringLiteral("[D]");
    if (t == QStringLiteral("techreport")) return QStringLiteral("[R]");
    if (t == QStringLiteral("online") || t == QStringLiteral("misc")) return QStringLiteral("[EB/OL]");
    return QStringLiteral("[Z]");
}

QString container(const BibEntry& e) {
    for (const QString& key : {QStringLiteral("journal"), QStringLiteral("journaltitle"),
                               QStringLiteral("booktitle"), QStringLiteral("publisher"),
                               QStringLiteral("school"), QStringLiteral("institution")}) {
        const QString value = clean(e.get(key));
        if (!value.isEmpty()) return value;
    }
    return {};
}

QString title(const BibEntry& e) {
    const QString t = clean(e.title());
    return t.isEmpty() ? QStringLiteral("Untitled") : t;
}

QString pages(const BibEntry& e) {
    QString p = clean(e.get(QStringLiteral("pages")));
    p.replace(QStringLiteral("--"), QStringLiteral("–"));
    return p;
}

QString year(const BibEntry& e) {
    const QString y = clean(e.year());
    return y.isEmpty() ? QStringLiteral("n.d.") : y;
}

QString doi(const BibEntry& e) { return e.doi(); }

QString gbtWebAccessDate(const BibEntry& e, const FormatOptions& options) {
    if (!options.gbtWebAccessDate) return {};
    QString value = clean(e.get(QStringLiteral("urldate")));
    if (value.isEmpty()) value = clean(e.get(QStringLiteral("accessdate")));
    if (value.isEmpty()) return {};
    return QStringLiteral(" [引用日期:") + value + QStringLiteral("]");
}

QString vol(const BibEntry& e) { return clean(e.get(QStringLiteral("volume"))); }
QString num(const BibEntry& e) { return clean(e.get(QStringLiteral("number"))); }

} // namespace

QVector<CitationStyle> CitationFormatter::styles() {
    return {
        {QStringLiteral("gbt7714"), QStringLiteral("GB/T 7714-2015 顺序编码制"),
         QStringLiteral("顺序编码"), QStringLiteral("中国国家标准，理工科中文期刊与学位论文常用")},
        {QStringLiteral("gbt7714-author-date"), QStringLiteral("GB/T 7714-2015 著者-出版年制"),
         QStringLiteral("著者-出版年"), QStringLiteral("国标作者-年份变体，人文社科常用")},
        {QStringLiteral("apa"), QStringLiteral("APA 7th"), QStringLiteral("作者-年份"),
         QStringLiteral("心理学、教育学、社会科学常用")},
        {QStringLiteral("mla"), QStringLiteral("MLA 9th"), QStringLiteral("作者-页码"),
         QStringLiteral("语言文学、人文学科常用")},
        {QStringLiteral("chicago-author-date"), QStringLiteral("Chicago 17th（作者-年份）"),
         QStringLiteral("作者-年份"), QStringLiteral("历史、社会科学、自然科学均可")},
        {QStringLiteral("chicago-notes"), QStringLiteral("Chicago 17th（注释-书目）"),
         QStringLiteral("脚注/尾注"), QStringLiteral("人文艺术、历史研究常用")},
        {QStringLiteral("ieee"), QStringLiteral("IEEE"), QStringLiteral("顺序编码"),
         QStringLiteral("电子、计算机、工程技术常用")},
        {QStringLiteral("vancouver"), QStringLiteral("Vancouver"), QStringLiteral("顺序编码"),
         QStringLiteral("医学、生物医学期刊常用")},
        {QStringLiteral("harvard"), QStringLiteral("Harvard（Cite Them Right）"),
         QStringLiteral("作者-年份"), QStringLiteral("英国高校与社会科学常用")},
        {QStringLiteral("acs"), QStringLiteral("ACS"), QStringLiteral("顺序编码"),
         QStringLiteral("化学与材料科学常用")},
        {QStringLiteral("ama"), QStringLiteral("AMA 11th"), QStringLiteral("顺序编码"),
         QStringLiteral("医学、临床与公共卫生常用")},
        {QStringLiteral("nature"), QStringLiteral("Nature"), QStringLiteral("短格式"),
         QStringLiteral("Nature 系列期刊")},
        {QStringLiteral("science"), QStringLiteral("Science"), QStringLiteral("短格式"),
         QStringLiteral("Science 系列期刊")},
        {QStringLiteral("cell"), QStringLiteral("Cell"), QStringLiteral("短格式"),
         QStringLiteral("Cell Press 期刊")},
        {QStringLiteral("elsevier"), QStringLiteral("Elsevier（作者-年份）"),
         QStringLiteral("作者-年份"), QStringLiteral("Elsevier 作者-年份制期刊")},
        {QStringLiteral("springer"), QStringLiteral("Springer Basic"), QStringLiteral("作者-年份"),
         QStringLiteral("Springer 自然科学期刊常用")},
        {QStringLiteral("cse"), QStringLiteral("CSE（Council of Science Editors）"),
         QStringLiteral("顺序编码"), QStringLiteral("生物学、生态学、农业科学常用")},
    };
}

QStringList CitationFormatter::styleIds() {
    QStringList ids;
    for (const CitationStyle& style : styles()) ids << style.id;
    return ids;
}

QString CitationFormatter::styleName(const QString& id) {
    for (const CitationStyle& style : styles()) {
        if (style.id == id) return style.name;
    }
    return QStringLiteral("GB/T 7714-2015 顺序编码制");
}

BibEntry CitationFormatter::demoEntry() {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = QStringLiteral("demo2024");
    e.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San and Li, Si and Wang, Wu"));
    e.fields.insert(QStringLiteral("title"), QStringLiteral("A Unified Framework for Scientific Writing"));
    e.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of Document Engineering"));
    e.fields.insert(QStringLiteral("year"), QStringLiteral("2024"));
    e.fields.insert(QStringLiteral("volume"), QStringLiteral("12"));
    e.fields.insert(QStringLiteral("number"), QStringLiteral("3"));
    e.fields.insert(QStringLiteral("pages"), QStringLiteral("101--118"));
    e.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1000/jde.2024.101"));
    return e;
}

QString CitationFormatter::format(const BibEntry& e, const QString& id, int index,
                                  const FormatOptions& options) {
    QList<Person> people;
    for (const QString& a : e.authors()) people.append(parsePerson(a));
    const QString serial = QStringLiteral("[%1]").arg(qMax(1, index));
    const QString t = title(e);
    const QString c = container(e);
    const QString y = year(e);
    const QString v = vol(e);
    const QString n = num(e);
    const QString p = pages(e);
    const QString d = doi(e);

    if (id == QStringLiteral("gbt7714")) {
        QString s = serial + QStringLiteral(" ")
                    + authorList(people, id, qMax(1, options.gbtAuthorLimit), options)
                    + QStringLiteral(". ");
        s += t + (options.gbtSpaceBeforeMarker ? QStringLiteral(" ") : QString())
                + mark(e.type);
        if (!c.isEmpty()) s += QStringLiteral(". ") + c;
        s += QStringLiteral(", ") + y;
        if (!v.isEmpty()) s += QStringLiteral(", ") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(": ") + p;
        s += gbtWebAccessDate(e, options);
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" DOI: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("gbt7714-author-date")) {
        QString s = authorList(people, QStringLiteral("gbt7714"),
                               qMax(1, options.gbtAuthorLimit), options)
                    + QStringLiteral(". ");
        s += t + (options.gbtSpaceBeforeMarker ? QStringLiteral(" ") : QString())
                + mark(e.type) + QStringLiteral(". ") + c + QStringLiteral(", ") + y;
        if (!v.isEmpty()) s += QStringLiteral(", ") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(": ") + p;
        s += gbtWebAccessDate(e, options);
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" DOI: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("cse")) {
        QString s = serial + QStringLiteral(" ") + authorList(people, id, 6, options)
                    + QStringLiteral(". ") + t + QStringLiteral(". ");
        if (!c.isEmpty()) s += c + QStringLiteral(". ");
        s += y;
        if (!v.isEmpty()) s += QStringLiteral(";") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(":") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" doi:") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("apa")) {
        QString s = authorList(people, id, 20) + QStringLiteral(" (%1). %2. ").arg(y, t);
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(", ") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(", ") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d;
        return s;
    }
    if (id == QStringLiteral("mla")) {
        QString s = authorList(people, id, 2) + QStringLiteral(". \"%1.\" ").arg(t);
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(", vol. ") + v;
        if (!n.isEmpty()) s += QStringLiteral(", no. ") + n;
        s += QStringLiteral(", ") + y;
        if (!p.isEmpty()) s += QStringLiteral(", pp. ") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("chicago-author-date")) {
        QString s = authorList(people, QStringLiteral("chicago"), 10) + QStringLiteral(". ")
                    + y + QStringLiteral(". \"%1.\" ").arg(t);
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(" ") + v;
        if (!n.isEmpty()) s += QStringLiteral(" (") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(": ") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("chicago-notes")) {
        QString s = authorList(people, QStringLiteral("chicago"), 3) + QStringLiteral(". \"%1.\" ").arg(t);
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(" ") + v;
        s += QStringLiteral(" (") + y + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(": ") + p;
        s += QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("ieee")) {
        QString s = serial + QStringLiteral(" ") + authorList(people, id, 6) + QStringLiteral(", \"") + t + QStringLiteral(",\" ");
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(", vol. ") + v;
        if (!n.isEmpty()) s += QStringLiteral(", no. ") + n;
        if (!p.isEmpty()) s += QStringLiteral(", pp. ") + p;
        s += QStringLiteral(", ") + y + QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" doi: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("vancouver")) {
        QString s = QString::number(qMax(1, index)) + QStringLiteral(". ")
                    + authorList(people, id, 6) + QStringLiteral(". ") + t + QStringLiteral(". ");
        if (!c.isEmpty()) s += c + QStringLiteral(". ");
        s += y;
        if (!v.isEmpty()) s += QStringLiteral(";") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(":") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" doi: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("harvard")) {
        QString s = authorList(people, id, 3) + QStringLiteral(" (") + y + QStringLiteral(") '")
                    + t + QStringLiteral("', ");
        if (!c.isEmpty()) s += c;
        if (!v.isEmpty()) s += QStringLiteral(", ") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(", pp. ") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" doi: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("acs")) {
        QString s = authorList(people, id, 10) + QStringLiteral(" ") + t + QStringLiteral(". ")
                    + c + QStringLiteral(" ") + y;
        if (!v.isEmpty()) s += QStringLiteral(", ") + v;
        if (!p.isEmpty()) s += QStringLiteral(", ") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" DOI: ") + d + QStringLiteral(".");
        return s;
    }
    if (id == QStringLiteral("ama")) {
        QString s = QString::number(qMax(1, index)) + QStringLiteral(". ")
                    + authorList(people, id, 6) + QStringLiteral(". ") + t + QStringLiteral(". ");
        if (!c.isEmpty()) s += c + QStringLiteral(". ");
        s += y;
        if (!v.isEmpty()) s += QStringLiteral(";") + v;
        if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
        if (!p.isEmpty()) s += QStringLiteral(":") + p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" doi:") + d;
        return s;
    }
    if (id == QStringLiteral("nature") || id == QStringLiteral("science") ||
        id == QStringLiteral("cell")) {
        QString s = authorList(people, id, 5);
        if (people.size() > 5) s += QStringLiteral(" et al.");
        s += QStringLiteral(" ") + t + QStringLiteral(". ");
        if (!c.isEmpty()) s += c + QStringLiteral(" ");
        if (!v.isEmpty()) s += v + QStringLiteral(", ");
        if (!p.isEmpty()) s += p + QStringLiteral(" ");
        s += QStringLiteral("(") + y + QStringLiteral(").");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d;
        return s;
    }
    if (id == QStringLiteral("elsevier")) {
        QString s = authorList(people, id, 10) + QStringLiteral(", ") + t + QStringLiteral(", ");
        if (!c.isEmpty()) s += c + QStringLiteral(" ");
        if (!v.isEmpty()) s += v + QStringLiteral(" ");
        s += QStringLiteral("(") + y + QStringLiteral(") ");
        if (!p.isEmpty()) s += p;
        s += QStringLiteral(".");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d;
        return s;
    }
    if (id == QStringLiteral("springer")) {
        QString s = authorList(people, id, 6) + QStringLiteral(". ") + t + QStringLiteral(". ");
        if (!c.isEmpty()) s += c + QStringLiteral(" ");
        if (!v.isEmpty()) s += v;
        if (!p.isEmpty()) s += QStringLiteral(", ") + p;
        s += QStringLiteral(" (") + y + QStringLiteral(").");
        if (!d.isEmpty()) s += QStringLiteral(" https://doi.org/") + d;
        return s;
    }
    QString s = serial + QStringLiteral(" ") + authorList(people, id, 6) + QStringLiteral(". ")
                + t + QStringLiteral(". ");
    if (!c.isEmpty()) s += c + QStringLiteral(". ");
    s += y;
    if (!v.isEmpty()) s += QStringLiteral(";") + v;
    if (!n.isEmpty()) s += QStringLiteral("(") + n + QStringLiteral(")");
    if (!p.isEmpty()) s += QStringLiteral(":") + p;
    s += QStringLiteral(".");
    if (!d.isEmpty()) s += QStringLiteral(" doi:") + d;
    return s;
}

QString CitationFormatter::formatBibliography(const QList<BibEntry>& entries,
                                              const QString& styleId,
                                              const FormatOptions& options) {
    QStringList lines;
    int index = 1;
    for (const BibEntry& entry : entries) {
        lines << format(entry, styleId, index++, options);
    }
    return lines.join(QStringLiteral("\n"));
}

QString CitationFormatter::sample(const QString& id) {
    return format(demoEntry(), id, 1);
}

} // namespace PaperStudio::Bib