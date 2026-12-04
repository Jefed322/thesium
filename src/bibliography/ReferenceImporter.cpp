#include "ReferenceImporter.h"

#include "BibParser.h"
#include "CitationKeyGenerator.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace PaperStudio::Bib {

namespace {

QString cleanLine(const QString& value) {
    QString result = value;
    result.remove(QChar('\r'));
    return result.trimmed();
}

QString plainText(const QString& value) {
    QString result = value;
    result.remove(QChar('{'));
    result.remove(QChar('}'));
    return result.simplified();
}

QString fourDigitYear(const QString& value) {
    const QRegularExpression pattern(QStringLiteral("([0-9]{4})"));
    const QRegularExpressionMatch match = pattern.match(value);
    return match.hasMatch() ? match.captured(1) : QString();
}

QString risType(const QString& code) {
    if (code == QStringLiteral("JOUR")) return QStringLiteral("article");
    if (code == QStringLiteral("BOOK")) return QStringLiteral("book");
    if (code == QStringLiteral("CHAP")) return QStringLiteral("incollection");
    if (code == QStringLiteral("CONF") || code == QStringLiteral("MEET")) {
        return QStringLiteral("inproceedings");
    }
    if (code == QStringLiteral("THES")) return QStringLiteral("thesis");
    if (code == QStringLiteral("RPRT")) return QStringLiteral("techreport");
    if (code == QStringLiteral("ELEC") || code == QStringLiteral("WEB") ||
        code == QStringLiteral("GEN")) return QStringLiteral("misc");
    return QStringLiteral("misc");
}

QString uniqueKey(const BibEntry& entry, const QString& prefix, int index, QList<QString>& used) {
    QString key = entry.key;
    if (key.isEmpty()) {
        CitationKeyGenerator generator;
        key = generator.render(entry);
    }
    if (key.isEmpty()) key = prefix + QString::number(index);
    key = CitationKeyGenerator::makeUnique(key, used);
    used.append(key);
    return key;
}

void put(BibEntry* entry, const QString& field, const QString& value) {
    if (!value.isEmpty()) entry->fields.insert(field, value);
}

} // namespace

QByteArray ReferenceImporter::stripBom(QByteArray data) {
    if (data.startsWith(QByteArray::fromHex(QStringLiteral("efbbbf").toLatin1()))) data.remove(0, 3);
    if (data.startsWith(QByteArray::fromHex(QStringLiteral("fffe").toLatin1()))) data.remove(0, 2);
    if (data.startsWith(QByteArray::fromHex(QStringLiteral("feff").toLatin1()))) data.remove(0, 2);
    return data;
}

QString ReferenceImporter::textOf(const QByteArray& data) {
    const QByteArray cleaned = stripBom(data);
    const QString utf8 = QString::fromUtf8(cleaned);
    if (!utf8.contains(QChar::ReplacementCharacter)) return utf8;

    // v6.1.0: UTF-8 解码失败时回退到 GB18030/GBK（知网、万方中文题录常见编码）。
#ifdef Q_OS_WIN
    // Windows 下用系统 API 处理 CP936/GB18030，无需额外 Qt 模块。
    const int wideLen = MultiByteToWideChar(936, 0, cleaned.constData(),
                                            cleaned.size(), nullptr, 0);
    if (wideLen > 0) {
        QString out(wideLen, Qt::Uninitialized);
        MultiByteToWideChar(936, 0, cleaned.constData(), cleaned.size(),
                            reinterpret_cast<wchar_t*>(out.data()), wideLen);
        if (!out.contains(QChar::ReplacementCharacter)) return out;
    }
#endif
    return utf8;
}

ReferenceImporter::Format ReferenceImporter::detectFormat(const QByteArray& data, const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("bib") || suffix == QStringLiteral("bibtex")) return Format::Bib;
    if (suffix == QStringLiteral("enw")) return Format::Enw;
    if (suffix == QStringLiteral("ris")) return Format::Ris;
    if (suffix == QStringLiteral("nbib") || suffix == QStringLiteral("nlm")) return Format::Nbib;
    if (suffix == QStringLiteral("ciw")) return Format::Ciw;

    const QString text = textOf(data);
    // Qt 6 的 QString::contains(QRegularExpression) 不接受 PatternOptions 参数，
    // 必须在正则对象上设置选项。
    const auto hasLine = [&text](const QString& pattern) {
        QRegularExpression re(pattern);
        re.setPatternOptions(QRegularExpression::MultilineOption);
        return text.contains(re);
    };
    if (hasLine(QStringLiteral("^[ \\t]*@[A-Za-z]+[ \\t]*\\{"))) return Format::Bib;
    // PubMed nbib 必须先于 RIS：两者都使用 "XX  - value" 形式，
    // 但 nbib 有 PMID/PMCID/LID/AID 等独有标签可区分。
    if (hasLine(QStringLiteral("^(PMID|PMCID|LID|AID|MH|JT|DP)[ \\t]{0,2}-[ \\t]"))) {
        return Format::Nbib;
    }
    if (hasLine(QStringLiteral("^[A-Za-z][A-Za-z0-9][ \\t]{2}-[ \\t]"))) return Format::Ris;
    if (hasLine(QStringLiteral("^[ \\t]*%[A-Za-z0-9][ \\t]"))) return Format::Enw;
    // Web of Science ciw: "FN <software>", "PT ", "AU ", "TI ", "ER "
    if (hasLine(QStringLiteral("^FN [^\\r\\n]*")) && hasLine(QStringLiteral("^ER[ \\t]*$"))) {
        return Format::Ciw;
    }
    return Format::Unknown;
}

QString ReferenceImporter::formatName(Format format) {
    switch (format) {
    case Format::Bib: return QStringLiteral("BibTeX");
    case Format::Enw: return QStringLiteral("EndNote");
    case Format::Ris: return QStringLiteral("RIS");
    case Format::Nbib: return QStringLiteral("PubMed/NLM");
    case Format::Ciw: return QStringLiteral("Web of Science");
    case Format::Auto: return QStringLiteral("auto");
    case Format::Unknown: break;
    }
    return QStringLiteral("unknown");
}

ImportResult ReferenceImporter::fromFile(const QString& path, Format hint) {
    ImportResult result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.issues << QStringLiteral("Cannot open reference file: ") + path;
        return result;
    }
    const QByteArray data = file.readAll();
    file.close();
    const Format format = hint == Format::Auto ? detectFormat(data, path) : hint;
    return fromData(data, format);
}

ImportResult ReferenceImporter::fromData(const QByteArray& data, Format hint) {
    const Format format = hint == Format::Auto ? detectFormat(data) : hint;
    switch (format) {
    case Format::Bib: return parseBibData(data);
    case Format::Enw: return parseEnwData(data);
    case Format::Ris: return parseRisData(data);
    case Format::Nbib: return parseNbibData(data);
    case Format::Ciw: return parseCiwData(data);
    case Format::Auto:
    case Format::Unknown: break;
    }
    ImportResult result;
    result.issues << QStringLiteral("Unrecognized reference format (expected .bib, .enw, .ris, .nbib or .ciw).");
    return result;
}

ImportResult ReferenceImporter::parseBibData(const QByteArray& data) {
    ImportResult result;
    const ParseResult parsed = parseBib(textOf(data));
    for (BibEntry entry : parsed.entries) {
        // BibTeX 用花括号保护大小写；导入到文献库时按展示文本去掉这些标记，
        // 与 .enw/.ris 的 plainText 行为保持一致。
        for (const QString& field : {QStringLiteral("title"), QStringLiteral("booktitle"),
                                     QStringLiteral("journal"), QStringLiteral("author")}) {
            const QString value = entry.get(field);
            if (value.isEmpty()) continue;
            QString display = value;
            display.remove(QChar('{'));
            display.remove(QChar('}'));
            entry.fields.insert(field, display.simplified());
        }
        result.entries.append(entry);
    }
    for (const ParseIssue& issue : parsed.issues) {
        result.issues << QStringLiteral("BibTeX line %1: %2").arg(issue.line).arg(issue.message);
    }
    if (parsed.entries.isEmpty() && parsed.issues.isEmpty()) {
        result.issues << QStringLiteral("No BibTeX entries found.");
    }
    return result;
}

ImportResult ReferenceImporter::parseEnwData(const QByteArray& data) {
    ImportResult result;
    QList<QString> used;
    const QString text = textOf(data);
    const QStringList lines = text.split('\n');

    BibEntry current;
    QStringList authors;
    QStringList keywords;
    bool hasContent = false;
    int recordIndex = 0;

    auto finalize = [&]() {
        if (!hasContent) return;
        ++recordIndex;
        put(&current, QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
        put(&current, QStringLiteral("keywords"), keywords.join(QStringLiteral(", ")));
        if (current.get(QStringLiteral("year")).isEmpty()) {
            put(&current, QStringLiteral("year"), fourDigitYear(current.get(QStringLiteral("date"))));
        }
        if (current.get(QStringLiteral("title")).isEmpty()) {
            result.issues << QStringLiteral("EndNote record %1 has no title.").arg(recordIndex);
        }
        current.key = uniqueKey(current, QStringLiteral("enw"), recordIndex, used);
        current.source = QStringLiteral("endnote");
        result.entries.append(current);
        current = BibEntry();
        authors.clear();
        keywords.clear();
        hasContent = false;
    };

    for (const QString& rawLine : lines) {
        const QString line = cleanLine(rawLine);
        if (line.isEmpty()) {
            finalize();
            continue;
        }
        if (!line.startsWith(QChar('%'))) continue;
        const QString code = line.size() > 1 ? line.at(1).toUpper() : QString();
        const QString value = line.size() > 2 ? cleanLine(line.mid(2)) : QString();
        if (value.isEmpty()) continue;
        if (code == QStringLiteral("T") && current.fields.contains(QStringLiteral("title"))) {
            finalize();
        }
        hasContent = true;
        if (code == QStringLiteral("A")) {
            authors << plainText(value);
        } else if (code == QStringLiteral("T")) {
            put(&current, QStringLiteral("title"), plainText(value));
        } else if (code == QStringLiteral("J")) {
            put(&current, QStringLiteral("journal"), plainText(value));
        } else if (code == QStringLiteral("Y")) {
            put(&current, QStringLiteral("year"), fourDigitYear(value));
        } else if (code == QStringLiteral("V")) {
            put(&current, QStringLiteral("volume"), plainText(value));
        } else if (code == QStringLiteral("N")) {
            put(&current, QStringLiteral("number"), plainText(value));
        } else if (code == QStringLiteral("P")) {
            put(&current, QStringLiteral("pages"), plainText(value));
        } else if (code == QStringLiteral("D")) {
            put(&current, QStringLiteral("date"), plainText(value));
        } else if (code == QStringLiteral("X")) {
            put(&current, QStringLiteral("abstract"), plainText(value));
        } else if (code == QStringLiteral("U")) {
            put(&current, QStringLiteral("url"), plainText(value));
        } else if (code == QStringLiteral("K")) {
            keywords << plainText(value);
        } else if (code == QStringLiteral("1")) {
            put(&current, QStringLiteral("publisher"), plainText(value));
        } else if (code == QStringLiteral("8")) {
            put(&current, QStringLiteral("doi"), plainText(value));
        }
    }
    finalize();

    if (result.entries.isEmpty() && result.issues.isEmpty()) {
        result.issues << QStringLiteral("No EndNote records found.");
    }
    for (BibEntry& entry : result.entries) {
        if (!entry.get(QStringLiteral("journal")).isEmpty()) {
            entry.type = QStringLiteral("article");
        } else if (!entry.get(QStringLiteral("publisher")).isEmpty()) {
            entry.type = QStringLiteral("book");
        } else {
            entry.type = QStringLiteral("misc");
        }
    }
    return result;
}

ImportResult ReferenceImporter::parseRisData(const QByteArray& data) {
    ImportResult result;
    QList<QString> used;
    const QRegularExpression tagLine(QStringLiteral("^([A-Za-z][A-Za-z0-9])[ \\t]{2}-[ \\t]?(.*)$"));

    BibEntry current;
    QStringList authors;
    QStringList keywords;
    QString startPage;
    QString endPage;
    bool hasContent = false;
    int recordIndex = 0;

    auto finalize = [&]() {
        if (!hasContent) return;
        ++recordIndex;
        put(&current, QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
        put(&current, QStringLiteral("keywords"), keywords.join(QStringLiteral(", ")));
        if (!startPage.isEmpty() || !endPage.isEmpty()) {
            const QString pages = endPage.isEmpty() ? startPage : startPage + QStringLiteral("-") + endPage;
            put(&current, QStringLiteral("pages"), pages);
        }
        if (current.get(QStringLiteral("title")).isEmpty()) {
            result.issues << QStringLiteral("RIS record %1 has no title.").arg(recordIndex);
        }
        current.key = uniqueKey(current, QStringLiteral("ris"), recordIndex, used);
        current.source = QStringLiteral("ris");
        result.entries.append(current);
        current = BibEntry();
        authors.clear();
        keywords.clear();
        startPage.clear();
        endPage.clear();
        hasContent = false;
    };

    const QString text = textOf(data);
    for (const QString& rawLine : text.split('\n')) {
        const QString line = cleanLine(rawLine);
        if (line.isEmpty()) continue;
        const QRegularExpressionMatch match = tagLine.match(line);
        if (!match.hasMatch()) continue;
        const QString tag = match.captured(1).toUpper();
        const QString value = cleanLine(match.captured(2));
        if (tag == QStringLiteral("TY")) {
            if (hasContent) finalize();
            current.type = risType(value.toUpper());
            hasContent = true;
            continue;
        }
        if (tag == QStringLiteral("ER")) {
            finalize();
            continue;
        }
        if (value.isEmpty()) continue;
        hasContent = true;
        if (tag == QStringLiteral("AU") || tag == QStringLiteral("A1")) {
            authors << plainText(value);
        } else if (tag == QStringLiteral("TI") || tag == QStringLiteral("T1")) {
            put(&current, QStringLiteral("title"), plainText(value));
        } else if (tag == QStringLiteral("T2")) {
            put(&current, QStringLiteral("booktitle"), plainText(value));
        } else if (tag == QStringLiteral("JO") || tag == QStringLiteral("JF") ||
                   tag == QStringLiteral("JA")) {
            put(&current, QStringLiteral("journal"), plainText(value));
        } else if (tag == QStringLiteral("PY") || tag == QStringLiteral("Y1")) {
            put(&current, QStringLiteral("date"), plainText(value));
            put(&current, QStringLiteral("year"), fourDigitYear(value));
        } else if (tag == QStringLiteral("VL")) {
            put(&current, QStringLiteral("volume"), plainText(value));
        } else if (tag == QStringLiteral("IS")) {
            put(&current, QStringLiteral("number"), plainText(value));
        } else if (tag == QStringLiteral("SP")) {
            startPage = plainText(value);
        } else if (tag == QStringLiteral("EP")) {
            endPage = plainText(value);
        } else if (tag == QStringLiteral("DO")) {
            put(&current, QStringLiteral("doi"), plainText(value));
        } else if (tag == QStringLiteral("UR")) {
            put(&current, QStringLiteral("url"), plainText(value));
        } else if (tag == QStringLiteral("KW")) {
            keywords << plainText(value);
        } else if (tag == QStringLiteral("AB")) {
            put(&current, QStringLiteral("abstract"), plainText(value));
        }
    }
    finalize();

    if (result.entries.isEmpty() && result.issues.isEmpty()) {
        result.issues << QStringLiteral("No RIS records found.");
    }
    return result;
}

ImportResult ReferenceImporter::parseNbibData(const QByteArray& data) {
    ImportResult result;
    QList<QString> used;
    const QString text = textOf(data);
    // PubMed nbib 标签形如 "TI  - Title" / "PMID- 12345" / "AU  - Author"
    const QRegularExpression tagLine(QStringLiteral("^([A-Za-z]+)[ \\t]{0,2}-[ \\t]?(.*)$"));
    BibEntry current;
    QStringList authors;
    QStringList keywords;
    bool hasContent = false;
    int recordIndex = 0;

    auto finalize = [&]() {
        if (!hasContent) return;
        ++recordIndex;
        put(&current, QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
        put(&current, QStringLiteral("keywords"), keywords.join(QStringLiteral(", ")));
        if (current.get(QStringLiteral("year")).isEmpty()) {
            put(&current, QStringLiteral("year"), fourDigitYear(current.get(QStringLiteral("date"))));
        }
        if (current.get(QStringLiteral("title")).isEmpty()) {
            result.issues << QStringLiteral("PubMed record %1 has no title.").arg(recordIndex);
        }
        current.type = QStringLiteral("article");
        current.key = uniqueKey(current, QStringLiteral("pmid"), recordIndex, used);
        current.source = QStringLiteral("pubmed");
        result.entries.append(current);
        current = BibEntry();
        authors.clear();
        keywords.clear();
        hasContent = false;
    };

    for (const QString& rawLine : text.split('\n')) {
        const QString line = cleanLine(rawLine);
        const QRegularExpressionMatch match = tagLine.match(line);
        if (!match.hasMatch()) continue;
        const QString tag = match.captured(1).toUpper();
        const QString value = cleanLine(match.captured(2));
        if (tag == QStringLiteral("PMID") || tag == QStringLiteral("PMCID")) {
            if (hasContent) finalize();
            put(&current, QStringLiteral("pmid"), value);
            hasContent = true;
            continue;
        }
        if (tag == QStringLiteral("ER")) { finalize(); continue; }
        if (value.isEmpty()) continue;
        hasContent = true;
        if (tag == QStringLiteral("AU") || tag == QStringLiteral("A1")) {
            authors << plainText(value);
        } else if (tag == QStringLiteral("TI") || tag == QStringLiteral("BT")) {
            put(&current, QStringLiteral("title"), plainText(value));
        } else if (tag == QStringLiteral("JT") || tag == QStringLiteral("TA") || tag == QStringLiteral("T2")) {
            put(&current, QStringLiteral("journal"), plainText(value));
        } else if (tag == QStringLiteral("DP") || tag == QStringLiteral("Y1")) {
            put(&current, QStringLiteral("date"), plainText(value));
            put(&current, QStringLiteral("year"), fourDigitYear(value));
        } else if (tag == QStringLiteral("VI")) {
            put(&current, QStringLiteral("volume"), plainText(value));
        } else if (tag == QStringLiteral("IP")) {
            put(&current, QStringLiteral("number"), plainText(value));
        } else if (tag == QStringLiteral("PG")) {
            put(&current, QStringLiteral("pages"), plainText(value));
        } else if (tag == QStringLiteral("LID") || tag == QStringLiteral("AID") || tag == QStringLiteral("DOI")) {
            QString doi = plainText(value);
            doi.remove(QRegularExpression(QStringLiteral(" \\[doi\\]$")));
            put(&current, QStringLiteral("doi"), doi);
        } else if (tag == QStringLiteral("AB")) {
            put(&current, QStringLiteral("abstract"), plainText(value));
        } else if (tag == QStringLiteral("MH") || tag == QStringLiteral("KW")) {
            keywords << plainText(value);
        } else if (tag == QStringLiteral("UR") || tag == QStringLiteral("URL")) {
            put(&current, QStringLiteral("url"), plainText(value));
        }
    }
    finalize();
    if (result.entries.isEmpty() && result.issues.isEmpty()) {
        result.issues << QStringLiteral("No PubMed records found.");
    }
    return result;
}

ImportResult ReferenceImporter::parseCiwData(const QByteArray& data) {
    ImportResult result;
    QList<QString> used;
    const QString text = textOf(data);
    // WoS ciw 标签形如 "AU author" / "TI title" / "SO source"
    const QRegularExpression tagLine(QStringLiteral("^([A-Z][A-Z0-9])[ \\t]+(.+)$"));
    BibEntry current;
    QStringList authors;
    QStringList keywords;
    bool hasContent = false;
    int recordIndex = 0;

    auto finalize = [&]() {
        if (!hasContent) return;
        ++recordIndex;
        put(&current, QStringLiteral("author"), authors.join(QStringLiteral(" and ")));
        put(&current, QStringLiteral("keywords"), keywords.join(QStringLiteral(", ")));
        if (current.get(QStringLiteral("year")).isEmpty()) {
            put(&current, QStringLiteral("year"), fourDigitYear(current.get(QStringLiteral("date"))));
        }
        if (current.get(QStringLiteral("title")).isEmpty()) {
            result.issues << QStringLiteral("Web of Science record %1 has no title.").arg(recordIndex);
        }
        current.type = QStringLiteral("article");
        current.key = uniqueKey(current, QStringLiteral("wos"), recordIndex, used);
        current.source = QStringLiteral("webofscience");
        result.entries.append(current);
        current = BibEntry();
        authors.clear();
        keywords.clear();
        hasContent = false;
    };

    for (const QString& rawLine : text.split('\n')) {
        const QString line = cleanLine(rawLine);
        if (line.startsWith(QStringLiteral("ER"))) { finalize(); continue; }
        const QRegularExpressionMatch match = tagLine.match(line);
        if (!match.hasMatch()) continue;
        const QString tag = match.captured(1).toUpper();
        const QString value = cleanLine(match.captured(2));
        if (tag == QStringLiteral("FN") || tag == QStringLiteral("VR")) continue;
        if (value.isEmpty()) continue;
        hasContent = true;
        if (tag == QStringLiteral("AU")) {
            authors << plainText(value);
        } else if (tag == QStringLiteral("TI")) {
            put(&current, QStringLiteral("title"), plainText(value));
        } else if (tag == QStringLiteral("SO") || tag == QStringLiteral("JT") || tag == QStringLiteral("JF")) {
            put(&current, QStringLiteral("journal"), plainText(value));
        } else if (tag == QStringLiteral("PY") || tag == QStringLiteral("Y1")) {
            put(&current, QStringLiteral("date"), plainText(value));
            put(&current, QStringLiteral("year"), fourDigitYear(value));
        } else if (tag == QStringLiteral("VL")) {
            put(&current, QStringLiteral("volume"), plainText(value));
        } else if (tag == QStringLiteral("IS")) {
            put(&current, QStringLiteral("number"), plainText(value));
        } else if (tag == QStringLiteral("PG") || tag == QStringLiteral("EP")) {
            put(&current, QStringLiteral("pages"), plainText(value));
        } else if (tag == QStringLiteral("DO") || tag == QStringLiteral("DI")) {
            put(&current, QStringLiteral("doi"), plainText(value));
        } else if (tag == QStringLiteral("AB")) {
            put(&current, QStringLiteral("abstract"), plainText(value));
        } else if (tag == QStringLiteral("DE") || tag == QStringLiteral("ID")) {
            keywords << plainText(value);
        } else if (tag == QStringLiteral("UR") || tag == QStringLiteral("LK")) {
            put(&current, QStringLiteral("url"), plainText(value));
        }
    }
    finalize();
    if (result.entries.isEmpty() && result.issues.isEmpty()) {
        result.issues << QStringLiteral("No Web of Science records found.");
    }
    return result;
}

} // namespace PaperStudio::Bib
