#include "TextStatistics.h"

#include <QChar>

namespace paper {

TextStats TextStatistics::count(const QString& latexSource) {
    TextStats stats;
    bool inComment = false;
    bool inCommand = false;
    bool inWord = false;
    int cjk = 0;
    int latinWords = 0;

    auto isCjk = [](QChar c) {
        const ushort u = c.unicode();
        return (u >= 0x4E00 && u <= 0x9FFF) || (u >= 0x3400 && u <= 0x4DBF);
    };
    auto isWordChar = [&](QChar c) {
        return c.isLetterOrNumber() || isCjk(c);
    };

    for (int i = 0; i < latexSource.size(); ++i) {
        const QChar c = latexSource.at(i);
        if (c == QChar('\n')) {
            inComment = false;
            inCommand = false;
            if (inWord) { ++latinWords; inWord = false; }
            continue;
        }
        if (inComment) continue;
        if (c == QChar('%') && (i == 0 || latexSource.at(i - 1) != QChar('\\'))) {
            inComment = true;
            continue;
        }
        if (inCommand) {
            if (!c.isLetter()) inCommand = false;
            else continue;
        }
        if (c == QChar('\\')) {
            if (inWord) { ++latinWords; inWord = false; }
            inCommand = true;
            continue;
        }
        if (c == QChar('{') || c == QChar('}') || c == QChar('$') || c == QChar('~')) {
            if (inWord) { ++latinWords; inWord = false; }
            continue;
        }
        if (isCjk(c)) {
            if (inWord) { ++latinWords; inWord = false; }
            ++cjk;
            ++stats.characters;
        } else if (c.isLetterOrNumber()) {
            if (!inWord) inWord = true;
            ++stats.characters;
        } else {
            if (inWord) { ++latinWords; inWord = false; }
        }
    }
    if (inWord) ++latinWords;

    stats.words = cjk + latinWords;
    stats.estimatedPages = qMax(1, (stats.words + 499) / 500);
    return stats;
}

} // namespace paper
