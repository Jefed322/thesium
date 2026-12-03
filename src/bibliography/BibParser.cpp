#include "BibParser.h"

#include <QRegularExpression>
#include <QStringList>

namespace PaperStudio::Bib {
namespace {

int lineOf(const QString& s, int pos) {
    return s.left(pos).count(QChar('\n')) + 1;
}

bool isWordChar(QChar c) {
    return c.isLetterOrNumber() || c == QChar('_') || c == QChar('-');
}

void skipWsComments(const QString& s, int& i) {
    const int n = s.size();
    while (i < n) {
        if (s.at(i).isSpace()) { ++i; }
        else if (s.at(i) == QChar('%')) {
            while (i < n && s.at(i) != QChar('\n')) ++i;
        } else break;
    }
}

/** i 指向 open；返回内部文本并推进 i 到 close 之后。 */
QString readBalanced(const QString& s, int& i, QChar open, QChar close) {
    const int n = s.size();
    if (i >= n || s.at(i) != open) return {};
    int depth = 0;
    QString out;
    while (i < n) {
        const QChar c = s.at(i);
        if (c == open) {
            ++depth;
            if (depth > 1) out.append(c);
        } else if (c == close) {
            --depth;
            if (depth == 0) { ++i; return out; }
            out.append(c);
        } else if (c == QChar('\\') && i + 1 < n) {
            out.append(c); out.append(s.at(i + 1)); i += 2;
            continue;
        } else {
            out.append(c);
        }
        ++i;
    }
    return out;  // 未闭合：调用方按 issues 处理
}

QString readQuoted(const QString& s, int& i) {
    const int n = s.size();
    if (i >= n || s.at(i) != QChar('"')) return {};
    ++i;
    QString out;
    while (i < n) {
        const QChar c = s.at(i);
        if (c == QChar('"')) { ++i; return out; }
        if (c == QChar('\\') && i + 1 < n) {
            out.append(c); out.append(s.at(i + 1)); i += 2; continue;
        }
        out.append(c);
        ++i;
    }
    return out;
}

QString readValue(const QString& s, int& i, const QMap<QString, QString>& macros) {
    const int n = s.size();
    skipWsComments(s, i);
    if (i >= n) return {};
    QString result;
    if (s.at(i) == QChar('{')) {
        result = readBalanced(s, i, QChar('{'), QChar('}'));
    } else if (s.at(i) == QChar('"')) {
        result = readQuoted(s, i);
    } else {
        const int start = i;
        while (i < n && s.at(i) != QChar(',') && s.at(i) != QChar('#')
               && s.at(i) != QChar('}') && s.at(i) != QChar(')')) ++i;
        const QString bare = s.mid(start, i - start).trimmed();
        result = macros.value(bare.toLower(), bare);
    }
    // # 拼接
    while (true) {
        const int save = i;
        skipWsComments(s, i);
        if (i < n && s.at(i) == QChar('#')) {
            ++i;
            skipWsComments(s, i);
            if (i >= n) break;
            QString piece;
            if (s.at(i) == QChar('{')) piece = readBalanced(s, i, QChar('{'), QChar('}'));
            else if (s.at(i) == QChar('"')) piece = readQuoted(s, i);
            else {
                const int start = i;
                while (i < n && s.at(i) != QChar(',') && s.at(i) != QChar('#')
                       && s.at(i) != QChar('}') && s.at(i) != QChar(')')) ++i;
                const QString bare = s.mid(start, i - start).trimmed();
                piece = macros.value(bare.toLower(), bare);
            }
            result += piece;
        } else {
            i = save;
            break;
        }
    }
    return result.trimmed();
}

} // namespace

ParseResult parseBib(const QString& text) {
    ParseResult result;
    const int n = text.size();
    int i = 0;
    skipWsComments(text, i);
    while (i < n) {
        if (text.at(i) != QChar('@')) {
            const int nl = text.indexOf(QChar('\n'), i);
            i = (nl == -1) ? n : nl + 1;
            skipWsComments(text, i);
            continue;
        }
        const int atPos = i;
        ++i;
        const int typeStart = i;
        while (i < n && isWordChar(text.at(i))) ++i;
        const QString entryType = text.mid(typeStart, i - typeStart).toLower();
        skipWsComments(text, i);
        if (i >= n || (text.at(i) != QChar('{') && text.at(i) != QChar('('))) {
            result.issues.append({ lineOf(text, atPos), QStringLiteral("@ 后缺少括号：%1").arg(entryType) });
            if (i < n) ++i;
            skipWsComments(text, i);
            continue;
        }
        const QChar open = text.at(i);
        const QChar close = (open == QChar('{')) ? QChar('}') : QChar(')');
        const int bodyStart = i + 1;
        QString body = readBalanced(text, i, open, close);
        if (i > n || (i > 0 && i <= n && text.at(i - 1) != close)) {
            result.issues.append({ lineOf(text, atPos), QStringLiteral("括号未闭合") });
            break;
        }
        Q_UNUSED(bodyStart)

        if (entryType == QStringLiteral("string") || entryType == QStringLiteral("preamble")
            || entryType == QStringLiteral("comment")) {
            if (entryType == QStringLiteral("string")) {
                static const QRegularExpression re(QStringLiteral("^\\s*([\\w-]+)\\s*=\\s*(.+)$"),
                                                   QRegularExpression::DotMatchesEverythingOption);
                const QRegularExpressionMatch m = re.match(body);
                if (m.hasMatch()) {
                    int p = 0;
                    const QString raw = m.captured(2);
                    result.macros.insert(m.captured(1).toLower(), readValue(raw, p, result.macros));
                }
            }
            continue;
        }

        static const QRegularExpression keyRe(QStringLiteral("^\\s*([^,\\s]+)\\s*,?(.*)$"),
                                              QRegularExpression::DotMatchesEverythingOption);
        const QRegularExpressionMatch km = keyRe.match(body);
        if (!km.hasMatch()) {
            result.issues.append({ lineOf(text, atPos), QStringLiteral("条目缺少 citation key") });
            continue;
        }
        const QString key = km.captured(1).trimmed();
        QString rest = km.captured(2);
        int j = 0;
        QMap<QString, QString> fields;
        fields.insert(QStringLiteral("type"), entryType.isEmpty() ? QStringLiteral("misc") : entryType);
        fields.insert(QStringLiteral("key"), key);
        skipWsComments(rest, j);
        while (j < rest.size()) {
            const int nameStart = j;
            while (j < rest.size() && rest.at(j) != QChar('=')) ++j;
            if (j >= rest.size()) break;
            const QString fname = rest.mid(nameStart, j - nameStart).trimmed().toLower();
            ++j;
            const QString value = readValue(rest, j, result.macros);
            if (!fname.isEmpty() && !value.isEmpty()) fields.insert(fname, value);
            skipWsComments(rest, j);
            if (j < rest.size() && rest.at(j) == QChar(',')) ++j;
            skipWsComments(rest, j);
        }
        BibEntry entry;
        entry.type = entryType.isEmpty() ? QStringLiteral("misc") : entryType;
        entry.key = key;
        entry.fields = fields;
        result.entries.append(entry);
    }
    return result;
}

QString writeBib(const QList<BibEntry>& entries) {
    QStringList blocks;
    for (const BibEntry& e : entries) blocks << e.toBib();
    return QStringLiteral("% PaperStudio bibliography\n") + blocks.join(QStringLiteral("\n\n")) + QStringLiteral("\n");
}

} // namespace PaperStudio::Bib
