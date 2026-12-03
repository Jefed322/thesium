#include "SpellCheckService.h"

#include <QFile>
#include <QSet>
#include <QTextStream>
#include <QStringConverter>

namespace paper {
namespace {

QSet<QString> loadWords() {
    QSet<QString> words;
    QFile file(QStringLiteral(":/dict/en_words.txt"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return words;
    QTextStream in(&file);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    in.setEncoding(QStringConverter::Utf8);
#else
    in.setCodec("UTF-8");
#endif
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed().toLower();
        if (!line.isEmpty() && !line.startsWith(QLatin1Char('#'))) words.insert(line);
    }
    return words;
}

} // namespace

bool SpellCheckService::available() {
    static const QSet<QString> words = loadWords();
    return !words.isEmpty();
}

QVector<SpellIssue> SpellCheckService::checkEnglish(const QString& text) {
    static const QSet<QString> words = loadWords();
    QVector<SpellIssue> issues;
    if (words.isEmpty()) return issues;

    bool inMath = false;
    int i = 0;
    while (i < text.size()) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('$')) { inMath = !inMath; ++i; continue; }
        if (ch == QLatin1Char('\\')) {
            // 跳过命令名与其后紧邻的花括号参数（cite/ref/label 的 key 不是英文词）。
            ++i;
            while (i < text.size() && text.at(i).isLetter()) ++i;
            if (i < text.size() && text.at(i) == QLatin1Char('{')) {
                int depth = 1;
                ++i;
                while (i < text.size() && depth > 0) {
                    if (text.at(i) == QLatin1Char('{')) ++depth;
                    else if (text.at(i) == QLatin1Char('}')) --depth;
                    ++i;
                }
            }
            continue;
        }
        if (inMath || !ch.isLetter()) { ++i; continue; }
        const int start = i;
        while (i < text.size() && (text.at(i).isLetter() || text.at(i) == QLatin1Char('\''))) ++i;
        const QString word = text.mid(start, i - start);
        if (word.size() < 3 || word == word.toUpper()) continue;
        if (!words.contains(word.toLower())) issues.append({start, i - start, word});
    }
    return issues;
}

} // namespace paper
