#include "FindReplaceHelper.h"

#include <QRegularExpression>

namespace paper {

namespace {

QRegularExpression buildPattern(const QString& pattern, const FindReplaceOptions& options) {
    QString source = options.useRegex ? pattern : QRegularExpression::escape(pattern);
    if (options.wholeWord) source = QStringLiteral("\\b(?:") + source + QStringLiteral(")\\b");
    QRegularExpression::PatternOptions flags = QRegularExpression::NoPatternOption;
    if (!options.caseSensitive) flags |= QRegularExpression::CaseInsensitiveOption;
    return QRegularExpression(source, flags);
}

} // namespace

QVector<FindMatch> FindReplaceHelper::findAll(const QString& text, const QString& pattern,
                                              const FindReplaceOptions& options) {
    QVector<FindMatch> matches;
    if (pattern.isEmpty()) return matches;
    const QRegularExpression re = buildPattern(pattern, options);
    if (!re.isValid()) return matches;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        matches.append({static_cast<int>(match.capturedStart()),
                        static_cast<int>(match.capturedEnd())});
        if (match.capturedLength() == 0) break; // 避免零长匹配死循环
    }
    return matches;
}

QString FindReplaceHelper::replaceAll(const QString& text, const QString& pattern,
                                      const QString& replacement,
                                      const FindReplaceOptions& options) {
    if (pattern.isEmpty()) return text;
    const QRegularExpression re = buildPattern(pattern, options);
    if (!re.isValid()) return text;
    QString result = text;
    return result.replace(re, replacement);
}

} // namespace paper
