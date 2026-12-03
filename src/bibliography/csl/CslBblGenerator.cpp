#include "CslBblGenerator.h"

#include <QRegularExpression>

namespace PaperStudio::Bib::csl {

QString CslBblGenerator::escapeLatex(const QString& text) {
    QString result;
    result.reserve(text.size());
    for (const QChar& ch : text) {
        switch (ch.unicode()) {
        case '\\': result += QStringLiteral("\\textbackslash{}"); break;
        case '{':  result += QStringLiteral("\\{"); break;
        case '}':  result += QStringLiteral("\\}"); break;
        case '&':  result += QStringLiteral("\\&"); break;
        case '%':  result += QStringLiteral("\\%"); break;
        case '$':  result += QStringLiteral("\\$"); break;
        case '#':  result += QStringLiteral("\\#"); break;
        case '_':  result += QStringLiteral("\\_"); break;
        case '~':  result += QStringLiteral("\\textasciitilde{}"); break;
        case '^':  result += QStringLiteral("\\textasciicircum{}"); break;
        default:   result += ch; break;
        }
    }
    return result;
}

QStringList CslBblGenerator::sanitizeKeys(const QStringList& keys) {
    QStringList result;
    for (int i = 0; i < keys.size(); ++i) {
        QString key = keys.at(i);
        key.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_:-]+")),
                    QStringLiteral("_"));
        if (key.isEmpty()) key = QStringLiteral("cite%1").arg(i + 1);
        result << key;
    }
    return result;
}

QStringList CslBblGenerator::splitEntries(const QString& bibliographyText, int expected) {
    QStringList paragraphs;
    QString current;
    for (const QString& line : bibliographyText.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) {
            if (!current.isEmpty()) {
                paragraphs << current.simplified();
                current.clear();
            }
            continue;
        }
        current += (current.isEmpty() ? QString() : QStringLiteral(" ")) + trimmed;
    }
    if (!current.isEmpty()) paragraphs << current.simplified();

    QStringList entries;
    const QRegularExpression leadingNumber(QStringLiteral("^\\[[0-9]+\\][ \\t]*"));
    for (QString paragraph : paragraphs) {
        const QString lower = paragraph.toLower();
        if (lower == QStringLiteral("bibliography") || lower == QStringLiteral("references") ||
            lower == QStringLiteral("works cited") || lower == QStringLiteral("bibliography:") ||
            lower == QStringLiteral("references:")) {
            continue;
        }
        paragraph.remove(leadingNumber);
        if (!paragraph.isEmpty()) entries << paragraph;
    }

    if (expected > 0) {
        if (entries.size() > expected) entries = entries.mid(0, expected);
        while (entries.size() < expected) entries << QString();
    }
    return entries;
}

QString CslBblGenerator::generate(const QStringList& keys,
                                  const QStringList& entries,
                                  const Options& options) {
    const QStringList safeKeys = sanitizeKeys(keys);
    QStringList lines;
    lines << QStringLiteral("\\begin{thebibliography}{") + options.width + QStringLiteral("}");
    for (int i = 0; i < safeKeys.size(); ++i) {
        const QString raw = i < entries.size() ? entries.at(i) : QString();
        QString body = raw.isEmpty() ? QStringLiteral("(no rendered entry)") : raw.simplified();
        if (options.escapeSpecialChars) body = escapeLatex(body);
        lines << QStringLiteral("\\bibitem{") + safeKeys.at(i) + QStringLiteral("} ") + body;
    }
    lines << QStringLiteral("\\end{thebibliography}");
    return lines.join(QChar('\n'));
}

QString CslBblGenerator::generate(const CslRenderResult& result,
                                  const QStringList& keys,
                                  const Options& options) {
    QStringList effectiveKeys = keys.isEmpty() ? result.citationKeys : keys;
    if (effectiveKeys.isEmpty()) {
        for (int i = 0; i < result.citationLabels.size(); ++i) {
            const QString label = result.citationLabels.at(i).simplified();
            const QRegularExpression number(QStringLiteral("[0-9]+"));
            const QRegularExpressionMatch match = number.match(label);
            effectiveKeys << (match.hasMatch() ? QStringLiteral("cite") + match.captured(0)
                                               : QStringLiteral("cite%1").arg(i + 1));
        }
    }
    if (effectiveKeys.isEmpty()) effectiveKeys << QStringLiteral("cite1");
    const QStringList entries = splitEntries(result.bibliographyBbl, effectiveKeys.size());
    return generate(effectiveKeys, entries, options);
}

} // namespace PaperStudio::Bib::csl
