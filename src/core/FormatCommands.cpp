#include "FormatCommands.h"

#include <QStringList>
#include <cmath>

namespace paper {
namespace {

QString repeatSpace(int n) {
    return QString(n, QLatin1Char(' '));
}

QString headingCommand(int level) {
    switch (level) {
    case 1: return QStringLiteral("section");
    case 2: return QStringLiteral("subsection");
    case 3: return QStringLiteral("subsubsection");
    case 4: return QStringLiteral("paragraph");
    case 5: return QStringLiteral("subparagraph");
    case 6: return QStringLiteral("chapter");
    default: return QString();
    }
}

} // namespace

int FormatCommands::matchBrace(const QString& source, int openPos) {
    if (openPos < 0 || openPos >= source.size() || source.at(openPos) != QLatin1Char('{')) {
        return -1;
    }
    int depth = 0;
    for (int i = openPos; i < source.size(); ++i) {
        if (source.at(i) == QLatin1Char('\\')) {
            ++i;
            continue;
        }
        if (source.at(i) == QLatin1Char('{')) ++depth;
        else if (source.at(i) == QLatin1Char('}')) {
            --depth;
            if (depth == 0) return i;
        }
    }
    return -1;
}

QString FormatCommands::escapeBraces(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < text.size()) {
            out.append(ch);
            out.append(text.at(++i));
        } else if (ch == QLatin1Char('}')) {
            out.append(QLatin1Char('\\'));
            out.append(ch);
        } else {
            out.append(ch);
        }
    }
    return out;
}

QPair<int, int> FormatCommands::paragraphRange(const QString& source, int pos) {
    const int p = qBound(0, pos, int(source.size()));
    const int start = source.lastIndexOf(QChar('\n'), qMax(0, p - 1)) + 1;
    const int nl = source.indexOf(QChar('\n'), p);
    const int end = nl < 0 ? source.size() : nl;
    if (start <= end) return qMakePair(start, end);
    return qMakePair(end, start);
}

Tri FormatCommands::inlineState(const QString& source, int pos, int len, const QString& cmd) {
    if (cmd.isEmpty()) return Tri::Off;
    const QString open = QLatin1Char('\\') + cmd + QLatin1Char('{');
    if (len > 0) {
    const int p = qBound(0, pos, int(source.size()));
    const QString sel = source.mid(p, qMin(len, int(source.size()) - p));
        if (sel.startsWith(open) && sel.endsWith(QLatin1Char('}')) &&
            matchBrace(sel, open.size() - 1) == sel.size() - 1) {
            return Tri::On;
        }
        if (sel.contains(open)) return Tri::Mixed;
        return Tri::Off;
    }
    const int p = qBound(0, pos, source.size());
    const int left = source.lastIndexOf(open, p);
    if (left < 0) return Tri::Off;
    const int close = matchBrace(source, left + open.size() - 1);
    if (close < 0) return Tri::Off;
    const int inside = left + open.size();
    return (inside <= p && p <= close) ? Tri::On : Tri::Off;
}

FormatResult FormatCommands::toggleInline(const QString& source, int pos, int len,
                                          const QString& cmd) {
    FormatResult r;
    if (cmd.isEmpty()) {
        r.error = QStringLiteral("格式命令为空");
        return r;
    }
    const int p = qBound(0, pos, int(source.size()));
    const int n = qBound(0, len, int(source.size()) - p);
    const QString open = QLatin1Char('\\') + cmd + QLatin1Char('{');

    if (n > 0) {
        const QString sel = source.mid(p, n);
        if (sel.startsWith(open) && sel.endsWith(QLatin1Char('}')) &&
            matchBrace(sel, open.size() - 1) == sel.size() - 1) {
            const QString content = sel.mid(open.size(), sel.size() - open.size() - 1);
            r.newSource = source.left(p) + content + source.mid(p + n);
            r.cursorAfter = p;
            r.selectionAfter = content.size();
        } else {
            const QString ins = open + escapeBraces(sel) + QLatin1Char('}');
            r.newSource = source.left(p) + ins + source.mid(p + n);
            r.cursorAfter = p + open.size() + n; // 光标留在右花括号之前
            r.selectionAfter = 0;
        }
    } else {
        const QString ins = open + QLatin1Char('}');
        r.newSource = source.left(p) + ins + source.mid(p);
        r.cursorAfter = p + open.size();
        r.selectionAfter = 0;
    }

    r.ok = true;
    r.changed = (r.newSource != source);
    r.label = QStringLiteral("format-") + cmd;
    return r;
}

FormatResult FormatCommands::setHeading(const QString& source, int pos, int len, int level) {
    FormatResult r;
    QPair<int, int> range = paragraphRange(source, pos);
    if (len > 0) range.second = paragraphRange(source, pos + len - 1).second;
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString line = source.mid(start, end - start);

    int i = 0;
    while (i < line.size() && line.at(i).isSpace()) ++i;
    const QStringList names = {QStringLiteral("subsubsection"), QStringLiteral("subsection"),
                               QStringLiteral("section"), QStringLiteral("subparagraph"),
                               QStringLiteral("paragraph"), QStringLiteral("chapter")};
    QString found;
    for (const QString& name : names) {
        const QString prefix = QLatin1Char('\\') + name + QLatin1Char('{');
        if (line.mid(i).startsWith(prefix)) { found = name; break; }
    }

    QString newLine;
    if (!found.isEmpty()) {
        const int bracePos = i + 1 + found.size(); // '{' 的下标
        const int argStart = bracePos + 1;         // 第一个内容字符
        const int close = matchBrace(line, bracePos);
        if (close < 0) { r.error = QStringLiteral("标题命令缺少右花括号"); return r; }
        const QString content = line.mid(argStart, close - argStart);
        if (level == 0) {
            newLine = line.left(i) + content + line.mid(close + 1);
            r.cursorAfter = start + i;
        } else {
            const QString cmd = headingCommand(level);
            const QString repl = QLatin1Char('\\') + cmd + QLatin1Char('{');
            newLine = line.left(i) + repl + content + QLatin1Char('}') + line.mid(close + 1);
            r.cursorAfter = start + i + repl.size() + content.size();
        }
    } else {
        if (level == 0) {
            r.ok = true;
            r.changed = false;
            r.cursorAfter = pos;
            return r;
        }
        const QString cmd = headingCommand(level);
        const QString prefix = QLatin1Char('\\') + cmd + QLatin1Char('{');
        const QString leading = repeatSpace(i);
        const QString text = line.mid(i).trimmed();
        newLine = leading + prefix + text + QLatin1Char('}');
        r.cursorAfter = start + leading.size() + prefix.size() + text.size();
    }

    r.newSource = source.left(start) + newLine + source.mid(end);
    r.ok = true;
    r.changed = (r.newSource != source);
    r.label = QStringLiteral("format-heading");
    return r;
}

FormatResult FormatCommands::wrapRange(const QString& source, int pos, int len,
                                       const QString& prefix, const QString& suffix,
                                       const QString& label) {
    FormatResult r;
    QPair<int, int> range = len > 0
        ? qMakePair(int(qBound(0, pos, int(source.size()))),
                    int(qMin(int(source.size()), qMax(0, pos) + len)))
        : paragraphRange(source, pos);
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString content = source.mid(start, end - start);
    r.newSource = source.left(start) + prefix + content + suffix + source.mid(end);
    r.cursorAfter = start + prefix.size();
    r.selectionAfter = content.size();
    r.ok = true;
    r.changed = (r.newSource != source);
    r.label = label;
    return r;
}

FormatResult FormatCommands::setSize(const QString& source, int pos, int len, int pt) {
    if (pt <= 0) {
        FormatResult r;
        r.error = QStringLiteral("字号无效");
        return r;
    }
    const int leading = qMax(1, qRound(pt * 1.2));
    const QString prefix = QStringLiteral("{\\fontsize{%1}{%2}\\selectfont ")
                               .arg(pt).arg(leading);
    return wrapRange(source, pos, len, prefix, QStringLiteral("}"),
                     QStringLiteral("format-size"));
}

FormatResult FormatCommands::setColor(const QString& source, int pos, int len,
                                      const QString& hexRgb) {
    FormatResult r;
    if (hexRgb.size() != 6) {
        r.error = QStringLiteral("颜色值应为 RRGGBB");
        return r;
    }
    const QString prefix = QStringLiteral("\\textcolor[HTML]{%1}{").arg(hexRgb);
    r = wrapRange(source, pos, len, prefix, QStringLiteral("}"),
                  QStringLiteral("format-color"));
    if (!r.ok) return r;

    if (!source.contains(QStringLiteral("\\usepackage{xcolor}"))) {
        int insertAt = source.indexOf(QChar('\n'));
        QString ins;
        if (insertAt >= 0) {
            ++insertAt;
            ins = QStringLiteral("\\usepackage{xcolor}\n");
        } else {
            insertAt = 0;
            ins = QStringLiteral("\\usepackage{xcolor}\n");
        }
        r.newSource.insert(insertAt, ins);
        if (r.cursorAfter >= insertAt) r.cursorAfter += ins.size();
    }
    return r;
}

/** 在导言区幂等加载宏包；插入后同步光标偏移。 */
static void ensurePackage(FormatResult& r, const QString& package) {
    const QString needle = QStringLiteral("\\usepackage{%1}").arg(package);
    if (r.newSource.contains(needle)) return;
    int at = r.newSource.indexOf(QStringLiteral("\\begin{document}"));
    if (at < 0) at = r.newSource.indexOf(QChar('\n'));
    if (at < 0) at = r.newSource.size();
    else if (r.newSource.at(at) == QChar('\n')) ++at;
    const QString ins = needle + QChar('\n');
    r.newSource.insert(at, ins);
    if (r.cursorAfter >= at) r.cursorAfter += ins.size();
}

/** 导言区幂等写入 \name{value}；重复项被移除，避免多次点击叠加。 */
static FormatResult setPreambleValue(const QString& source, const QString& name,
                                     const QString& value, const QString& label) {
    FormatResult r;
    const QString cmd = QLatin1Char('\\') + name + QLatin1Char('{');
    const QString written = cmd + value + QLatin1Char('}')
        + (name == QStringLiteral("linespread") ? QStringLiteral("\\selectfont") : QString());
    QString out = source;
    bool placed = false;
    int search = 0;
    while (search < out.size()) {
        const int at = out.indexOf(cmd, search);
        if (at < 0) break;
        const int open = at + cmd.size() - 1;
        const int close = FormatCommands::matchBrace(out, open);
        if (close < 0) break;
        if (!placed) {
            out.replace(at, close - at + 1, written);
            placed = true;
            search = at + written.size();
        } else {
            out.remove(at, close - at + 1);
            search = at;
        }
    }
    if (!placed) {
        int at = out.indexOf(QStringLiteral("\\begin{document}"));
        if (at < 0) at = out.indexOf(QChar('\n'));
        if (at < 0) at = out.size();
        else if (out.at(at) == QChar('\n')) ++at;
        out.insert(at, written + QChar('\n'));
    }
    r.newSource = out;
    r.cursorAfter = -1;
    r.ok = true;
    r.changed = (out != source);
    r.label = label;
    return r;
}

/** \parskip=<pt>pt 为合法 TeX 长度赋值，避免引入 setlength 花括号。 */
static FormatResult setParSkip(const QString& source, double pt) {
    FormatResult r;
    const QString head = QStringLiteral("\\parskip=");
    const QString value = QStringLiteral("%1pt").arg(pt, 0, 'f', 1);
    QString out = source;
    int at = 0;
    bool placed = false;
    while ((at = out.indexOf(head, at)) >= 0) {
        int end = at + head.size();
        while (end < out.size() && (out.at(end).isDigit() || out.at(end) == QLatin1Char('.')
                                    || out.at(end) == QLatin1Char('p') || out.at(end) == QLatin1Char('t'))) ++end;
        if (!placed) {
            out.replace(at, end - at, head + value);
            placed = true;
            at += head.size() + value.size();
        } else {
            int lineEnd = out.indexOf(QChar('\n'), at);
            out.remove(at, (lineEnd < 0 ? out.size() : lineEnd + 1) - at);
        }
    }
    if (!placed) {
        int insertAt = out.indexOf(QStringLiteral("\\begin{document}"));
        if (insertAt < 0) insertAt = out.indexOf(QChar('\n'));
        if (insertAt < 0) insertAt = out.size();
        else if (out.at(insertAt) == QChar('\n')) ++insertAt;
        out.insert(insertAt, head + value + QChar('\n'));
    }
    r.newSource = out;
    r.cursorAfter = -1;
    r.ok = true;
    r.changed = (out != source);
    r.label = QStringLiteral("format-parspacing");
    return r;
}

FormatResult FormatCommands::setAlignment(const QString& source, int pos, int len,
                                          const QString& env) {
    FormatResult r;
    if (env.isEmpty()) { r.error = QStringLiteral("对齐环境为空"); return r; }
    const QString actual = env == QStringLiteral("justify")
                               ? QStringLiteral("justifying") : env;
    QPair<int, int> range = len > 0
        ? qMakePair(paragraphRange(source, pos).first,
                    paragraphRange(source, pos + len - 1).second)
        : paragraphRange(source, pos);
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString body = source.mid(start, end - start);
    const QString begin = QLatin1Char('\\') + QStringLiteral("begin{") + actual + QLatin1Char('}');
    if (body.trimmed().startsWith(begin)) {
        r.ok = true;
        r.changed = false;
        r.cursorAfter = pos;
        return r;
    }
    const QString prefix = begin + QChar('\n');
    const QString suffix = QChar('\n') + QLatin1Char('\\') + QStringLiteral("end{") + actual + QLatin1Char('}');
    r = wrapRange(source, start, end - start, prefix, suffix,
                  QStringLiteral("format-align"));
    if (r.ok && env == QStringLiteral("justify")) ensurePackage(r, QStringLiteral("ragged2e"));
    return r;
}

FormatResult FormatCommands::toggleAlignment(const QString& source, int pos, int len,
                                             const QString& env) {
    const QString actual = env == QStringLiteral("justify")
                               ? QStringLiteral("justifying") : env;
    const QPair<int, int> range = len > 0
        ? qMakePair(paragraphRange(source, pos).first,
                    paragraphRange(source, pos + len - 1).second)
        : paragraphRange(source, pos);
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString begin = QLatin1Char('\\') + QStringLiteral("begin{") + actual + QLatin1Char('}');
    const QString endTag = QLatin1Char('\\') + QStringLiteral("end{") + actual + QLatin1Char('}');
    // 段落正文在 environment 外壳之间时，脱掉 \begin/\end 两行，保留正文。
    const int beginAt = source.lastIndexOf(begin, start);
    if (beginAt >= 0
        && source.mid(beginAt + begin.size(), start - beginAt - begin.size()).trimmed().isEmpty()) {
        const int endAt = source.indexOf(endTag, end);
        if (endAt >= 0 && source.mid(end, endAt - end).trimmed().isEmpty()) {
            const QString body = source.mid(start, end - start).trimmed();
            int after = endAt + endTag.size();
            if (after < source.size() && source.at(after) == QChar('\n')) ++after;
            FormatResult r;
            r.newSource = source.left(beginAt) + body + source.mid(after);
            r.cursorAfter = beginAt;
            r.ok = true;
            r.changed = (r.newSource != source);
            r.label = QStringLiteral("format-align-off");
            return r;
        }
    }
    return setAlignment(source, pos, len, env);
}

FormatResult FormatCommands::setLineSpacing(const QString& source, double factor) {
    if (!qIsFinite(factor) || factor < 0.8 || factor > 4.0) {
        FormatResult r;
        r.error = QStringLiteral("行距应在 0.8–4.0 之间");
        return r;
    }
    return setPreambleValue(source, QStringLiteral("linespread"),
                            QString::number(factor, 'f', 2), QStringLiteral("format-linespacing"));
}

FormatResult FormatCommands::setParagraphSpacing(const QString& source, double pt) {
    if (!qIsFinite(pt) || pt < 0 || pt > 72) {
        FormatResult r;
        r.error = QStringLiteral("段间距应在 0–72pt 之间");
        return r;
    }
    return setParSkip(source, pt);
}

FormatResult FormatCommands::wrapList(const QString& source, int pos, int len, bool numbered) {
    QPair<int, int> range = len > 0
        ? qMakePair(paragraphRange(source, pos).first,
                    paragraphRange(source, pos + len - 1).second)
        : paragraphRange(source, pos);
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString body = source.mid(start, end - start);
    const QString env = numbered ? QStringLiteral("enumerate") : QStringLiteral("itemize");

    QStringList lines = body.split(QChar('\n'));
    for (QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QStringLiteral("\\item"))) continue;
        const int first = line.indexOf(trimmed.at(0));
        line = line.left(first) + QStringLiteral("\\item ") + trimmed;
    }
    const QString prefix = QLatin1Char('\\') + QStringLiteral("begin{") + env + QLatin1Char('}') + QChar('\n');
    const QString suffix = QChar('\n') + QLatin1Char('\\') + QStringLiteral("end{") + env + QLatin1Char('}');
    return wrapRange(source, start, end - start, prefix + lines.join(QChar('\n')), suffix,
                     QStringLiteral("format-list"));
}

FormatResult FormatCommands::toggleList(const QString& source, int pos, int len, bool numbered) {
    const QPair<int, int> range = len > 0
        ? qMakePair(paragraphRange(source, pos).first,
                    paragraphRange(source, pos + len - 1).second)
        : paragraphRange(source, pos);
    const int start = range.first;
    const int end = qMax(start, range.second);
    const QString env = numbered ? QStringLiteral("enumerate") : QStringLiteral("itemize");
    const QString begin = QLatin1Char('\\') + QStringLiteral("begin{") + env + QLatin1Char('}');
    const QString endTag = QLatin1Char('\\') + QStringLiteral("end{") + env + QLatin1Char('}');
    const QString body = source.mid(start, end - start);
    int bodyStart = start;
    int beginAt = source.lastIndexOf(begin, start);
    if (beginAt >= 0
        && source.mid(beginAt + begin.size(), start - beginAt - begin.size()).trimmed().isEmpty()) {
        bodyStart = start;
    } else if (body.trimmed().startsWith(begin)) {
        beginAt = start + body.indexOf(begin);
        bodyStart = beginAt + begin.size();
    }
    if (beginAt >= 0) {
        const int endAt = source.indexOf(endTag, bodyStart);
        if (endAt >= 0) {
            QString inner = source.mid(bodyStart, endAt - bodyStart).trimmed();
            const QString item = QStringLiteral("\\item ");
            inner.replace(QString(QLatin1Char('\n')) + item, QString(QLatin1Char('\n')));
            if (inner.startsWith(item)) inner.remove(0, item.size());
            int after = endAt + endTag.size();
            if (after < source.size() && source.at(after) == QChar('\n')) ++after;
            FormatResult r;
            r.newSource = source.left(beginAt) + inner + source.mid(after);
            r.cursorAfter = beginAt;
            r.ok = true;
            r.changed = (r.newSource != source);
            r.label = QStringLiteral("format-list-off");
            return r;
        }
    }
    return wrapList(source, pos, len, numbered);
}

FormatResult FormatCommands::insertObject(const QString& source, int pos,
                                          const QString& snippet) {
    FormatResult r;
    if (snippet.isEmpty()) { r.error = QStringLiteral("插入内容为空"); return r; }
    const int p = qBound(0, pos, int(source.size()));
    r.newSource = source.left(p) + snippet + source.mid(p);
    r.cursorAfter = p + snippet.size();
    r.ok = true;
    r.changed = true;
    r.label = QStringLiteral("format-insert");
    return r;
}

} // namespace paper
