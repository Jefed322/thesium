#include "RevisionCodec.h"

#include <QDateTime>
#include <QUuid>
#include <algorithm>

namespace paper {

namespace {

const char* const kIns = "tsins";
const char* const kDel = "tsdel";

struct BraceSpan {
    int open = -1;   // '{' 位置
    int close = -1;  // 对应 '}' 位置（右开：content = mid(open+1, close-open-1)）
};

QString unescapeArg(const QString& value);

/** 从 pos 处的 '{' 找到配对 '}'；转义 \{ \} 不参与配对。 */
BraceSpan matchBrace(const QString& s, int pos) {
    BraceSpan span;
    if (pos < 0 || pos >= s.size() || s.at(pos) != QLatin1Char('{')) return span;
    span.open = pos;
    int depth = 0;
    for (int i = pos; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('\\')) {
            ++i;
            continue;
        }
        if (ch == QLatin1Char('{')) ++depth;
        if (ch == QLatin1Char('}')) {
            --depth;
            if (depth == 0) {
                span.close = i;
                return span;
            }
        }
    }
    span.open = -1;
    return span;
}

/** 跳过 \tsins 后的空白，返回第一个 '{' 的位置。 */
int skipSpaces(const QString& s, int pos) {
    while (pos < s.size() && s.at(pos).isSpace()) ++pos;
    return pos;
}

/**
 * 解析单条标记。cmdStart 指向反斜杠。
 * 返回 false 表示这不是一条合法标记（调用方继续向后扫描）。
 */
bool parseOne(const QString& s, int cmdStart, RevisionMark* out) {
    if (cmdStart < 0 || cmdStart >= s.size() || s.at(cmdStart) != QLatin1Char('\\')) {
        return false;
    }
    int i = cmdStart + 1;
    const QString ins = QString::fromLatin1(kIns);
    const QString del = QString::fromLatin1(kDel);
    RevisionMark::Kind kind = RevisionMark::Kind::Insert;
    if (s.mid(i, ins.size()) == ins && (i + ins.size() >= s.size() ||
        !s.at(i + ins.size()).isLetterOrNumber())) {
        kind = RevisionMark::Kind::Insert;
        i += ins.size();
    } else if (s.mid(i, del.size()) == del && (i + del.size() >= s.size() ||
        !s.at(i + del.size()).isLetterOrNumber())) {
        kind = RevisionMark::Kind::Delete;
        i += del.size();
    } else {
        return false;
    }

    i = skipSpaces(s, i);
    const BraceSpan idSpan = matchBrace(s, i);
    if (idSpan.open < 0 || idSpan.close < 0) return false;
    i = skipSpaces(s, idSpan.close + 1);
    const BraceSpan textSpan = matchBrace(s, i);
    if (textSpan.open < 0 || textSpan.close < 0) return false;

    if (out) {
        out->kind = kind;
        out->id = unescapeArg(s.mid(idSpan.open + 1, idSpan.close - idSpan.open - 1).trimmed());
        out->text = s.mid(textSpan.open + 1, textSpan.close - textSpan.open - 1);
        out->start = cmdStart;
        out->end = textSpan.close + 1;
        out->textStart = textSpan.open + 1;
        out->textEnd = textSpan.close;
    }
    return true;
}

/** author/id 里的花括号与反斜杠做转义，避免破坏标记结构。 */
QString escapeArg(const QString& value) {
    QString out;
    out.reserve(value.size());
    for (const QChar ch : value) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('{') ||
            ch == QLatin1Char('}')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

/** 反转义 \{ \} \\，与 escapeArg 成对。 */
QString unescapeArg(const QString& value) {
    QString out;
    out.reserve(value.size());
    for (int i = 0; i < value.size(); ++i) {
        if (value.at(i) == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar next = value.at(++i);
            if (next == QLatin1Char('\\') || next == QLatin1Char('{') ||
                next == QLatin1Char('}')) {
                out.append(next);
                continue;
            }
            out.append(QLatin1Char('\\'));
        }
        out.append(value.at(i));
    }
    return out;
}

QString markText(RevisionMark::Kind kind, const QString& id,
                 const QString& author, const QString& text) {
    const QString cmd = kind == RevisionMark::Kind::Insert
        ? QString::fromLatin1(kIns) : QString::fromLatin1(kDel);
    // author 放在 id 里用 '|' 分隔；parse 时拆出，兼容无 author 的旧标记。
    const QString arg = author.isEmpty() ? escapeArg(id)
        : escapeArg(id) + QStringLiteral("|") + escapeArg(author);
    return QStringLiteral("\\%1{%2}{%3}").arg(cmd, arg, text);
}

/** preamble 插入点：\begin{document} 之前，否则开头。 */
int preambleInsertPos(const QString& source) {
    const int docPos = source.indexOf(QStringLiteral("\\begin{document}"));
    return docPos >= 0 ? docPos : 0;
}

RevisionEdit makeEdit(const QString& source, int pos, int removed,
                      const QString& inserted, const QString& label) {
    RevisionEdit edit;
    edit.valid = true;
    edit.pos = pos;
    edit.removed = removed;
    edit.inserted = inserted;
    edit.label = label;
    edit.source = source.left(pos) + inserted + source.mid(pos + removed);
    return edit;
}

RevisionEdit emptyEdit() { return RevisionEdit(); }

/** 去壳：把标记整体替换为第二个参数（原文）。 */
RevisionEdit unwrap(const QString& source, const RevisionMark& mark,
                    const QString& label) {
    return makeEdit(source, mark.start, mark.end - mark.start, mark.text, label);
}

/** 去壳并删除：把标记整体替换为空。 */
RevisionEdit drop(const QString& source, const RevisionMark& mark,
                  const QString& label) {
    return makeEdit(source, mark.start, mark.end - mark.start, QString(), label);
}

} // namespace

bool RevisionCodec::hasMarks(const QString& source) {
    return source.contains(QStringLiteral("\\") + QString::fromLatin1(kIns)) ||
           source.contains(QStringLiteral("\\") + QString::fromLatin1(kDel));
}

QVector<RevisionMark> RevisionCodec::parse(const QString& source) {
    QVector<RevisionMark> marks;
    if (source.isEmpty()) return marks;

    for (int i = 0; i < source.size(); ++i) {
        if (source.at(i) != QLatin1Char('\\')) continue;
        // 跳过转义的 '\\'：前一个字符是奇数个反斜杠时，当前反斜杠是字面量。
        int slashes = 0;
        for (int k = i - 1; k >= 0 && source.at(k) == QLatin1Char('\\'); --k) ++slashes;
        if (slashes % 2 == 1) continue;

        RevisionMark mark;
        if (!parseOne(source, i, &mark)) continue;
        if (mark.id.isEmpty()) continue;
        // author 与 id 分离（escapeArg 在 id 参数里编码了 "id|author"）。
        const int sep = mark.id.indexOf(QLatin1Char('|'));
        if (sep >= 0) {
            mark.author = mark.id.mid(sep + 1);
            mark.id.truncate(sep);
        }
        marks.append(mark);
        i = mark.end - 1;
    }
    return marks;
}

bool RevisionCodec::find(const QString& source, const QString& id, RevisionMark* out) {
    const QVector<RevisionMark> marks = parse(source);
    for (const RevisionMark& mark : marks) {
        if (mark.id == id) {
            if (out) *out = mark;
            return true;
        }
    }
    return false;
}

QString RevisionCodec::ensurePreambleSource(const QString& source) {
    const QString insMacro = QStringLiteral("\\providecommand{\\tsins}[2]{#2}");
    const QString delMacro = QStringLiteral("\\providecommand{\\tsdel}[2]{}");
    if (source.contains(QStringLiteral("\\newcommand{\\tsins}")) ||
        source.contains(QStringLiteral("\\providecommand{\\tsins}")) ||
        source.contains(QStringLiteral("\\renewcommand{\\tsins}"))) {
        return source;
    }
    const QString snippet = insMacro + QStringLiteral("\n") + delMacro + QStringLiteral("\n");
    const int docPos = source.indexOf(QStringLiteral("\\begin{document}"));
    if (docPos >= 0) {
        return source.left(docPos) + snippet + source.mid(docPos);
    }
    return snippet + source;
}

RevisionEdit RevisionCodec::ensurePreamble(const QString& source) {
    const QString next = ensurePreambleSource(source);
    if (next == source) return emptyEdit();
    const int insertPos = preambleInsertPos(source);
    return makeEdit(source, insertPos, 0, next.mid(insertPos, next.size() - source.size()),
                    QStringLiteral("track-preamble"));
}

/**
 * 在最终源码（含 preamble）上定位编辑。preamble 插在 \begin{document} 之前：
 * 若原 pos 在插入点之后，则最终坐标 = pos + macroLen；之前则不变。
 */
RevisionEdit markWithPreamble(const QString& source, int pos, int removed,
                              const QString& shell, const QString& label) {
    // 先在原源码上打标记，再整体注入 preamble。这样 pos/removed 始终对应原源码，
    // 调用方用 applyEdit(pos, removed, shellWithPreamble) 一次落盘即可。
    const QString marked = source.left(pos) + shell + source.mid(pos + removed);
    const QString finalSource = RevisionCodec::ensurePreambleSource(marked);
    RevisionEdit edit;
    edit.valid = true;
    edit.pos = pos;
    edit.removed = removed;
    const int insertPos = preambleInsertPos(source);
    const int macroLen = finalSource.size() - marked.size();
    if (macroLen > 0 && pos >= insertPos) {
        // preamble 插在 pos 之前：把 preamble 并入 inserted，保持单次 applyEdit 即可。
        edit.inserted = finalSource.mid(insertPos, macroLen) + shell;
        edit.source = finalSource;
    } else if (macroLen > 0) {
        edit.inserted = finalSource.mid(0, macroLen) + shell;
        edit.pos = 0;
        edit.source = finalSource;
    } else {
        edit.inserted = shell;
        edit.source = finalSource;
    }
    edit.label = label;
    return edit;
}

RevisionEdit RevisionCodec::markDelete(const QString& source, int pos, int removed,
                                       const QString& id, const QString& author) {
    pos = qBound(0, pos, source.size());
    removed = qBound(0, removed, source.size() - pos);
    const QString text = source.mid(pos, removed);
    const QString shell = markText(RevisionMark::Kind::Delete, id, author, text);
    return markWithPreamble(source, pos, removed, shell,
                            QStringLiteral("mark-delete"));
}

RevisionEdit RevisionCodec::markInsert(const QString& source, int pos, const QString& text,
                                       const QString& id, const QString& author) {
    pos = qBound(0, pos, source.size());
    const QString shell = markText(RevisionMark::Kind::Insert, id, author, text);
    return markWithPreamble(source, pos, 0, shell,
                            QStringLiteral("mark-insert"));
}

RevisionEdit RevisionCodec::accept(const QString& source, const QString& id) {
    RevisionMark mark;
    if (!find(source, id, &mark)) return emptyEdit();
    return mark.kind == RevisionMark::Kind::Insert
        ? unwrap(source, mark, QStringLiteral("accept-insert"))
        : drop(source, mark, QStringLiteral("accept-delete"));
}

RevisionEdit RevisionCodec::reject(const QString& source, const QString& id) {
    RevisionMark mark;
    if (!find(source, id, &mark)) return emptyEdit();
    return mark.kind == RevisionMark::Kind::Delete
        ? unwrap(source, mark, QStringLiteral("reject-delete"))
        : drop(source, mark, QStringLiteral("reject-insert"));
}

QVector<RevisionEdit> RevisionCodec::acceptAll(const QString& source) {
    QVector<RevisionEdit> edits;
    QVector<RevisionMark> marks = parse(source);
    std::sort(marks.begin(), marks.end(),
              [](const RevisionMark& a, const RevisionMark& b) { return a.start > b.start; });
    for (const RevisionMark& mark : marks) edits.append(accept(source, mark.id));
    return edits;
}

QVector<RevisionEdit> RevisionCodec::rejectAll(const QString& source) {
    QVector<RevisionEdit> edits;
    QVector<RevisionMark> marks = parse(source);
    std::sort(marks.begin(), marks.end(),
              [](const RevisionMark& a, const RevisionMark& b) { return a.start > b.start; });
    for (const RevisionMark& mark : marks) edits.append(reject(source, mark.id));
    return edits;
}

QString RevisionCodec::newId(const QString& author) {
    const QString stamp = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMddHHmmsszzz"));
    return QStringLiteral("rev-%1-%2").arg(stamp,
        QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
}

} // namespace paper
