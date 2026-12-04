#include "EditorInteraction.h"

#include <algorithm>

namespace paper {

QString EditorInteraction::indentForNextLine(const QString& source, int cursorPos) {
    const int pos = qBound(0, cursorPos, source.size());
    int lineStart = source.lastIndexOf(QLatin1Char('\n'), qMax(0, pos - 1)) + 1;
    QString current = source.mid(lineStart, pos - lineStart);
    // 光标正好位于换行之后（空的新行）时，按上一行内容决定缩进。
    if (pos > 0 && source.at(pos - 1) == QLatin1Char('\n')) {
        const int prevEnd = pos - 1;
        lineStart = source.lastIndexOf(QLatin1Char('\n'), qMax(0, prevEnd - 1)) + 1;
        current = source.mid(lineStart, prevEnd - lineStart);
    }
    QString indent;
    for (const QChar ch : current) {
        if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t')) indent += ch;
        else break;
    }
    const QString trimmed = current.trimmed();
    if (trimmed.contains(QStringLiteral("\\begin{"))
        && !trimmed.contains(QStringLiteral("\\end{"))) {
        indent += QStringLiteral("  ");
    }
    if (trimmed.startsWith(QStringLiteral("\\end{")) && indent.endsWith(QStringLiteral("  "))) {
        indent.chop(2);
    }
    return indent;
}

ColumnSelection EditorInteraction::columnSelection(const QString& source, int anchorPos,
                                                   int cursorPos) {
    ColumnSelection result;
    const int a = qBound(0, qMin(anchorPos, cursorPos), source.size());
    const int b = qBound(0, qMax(anchorPos, cursorPos), source.size());
    result.start = a;
    result.end = b;
    const QString block = source.mid(a, b - a);
    result.lines = block.split(QLatin1Char('\n'));
    result.text = result.lines.join(QStringLiteral("\n"));
    return result;
}

QString EditorInteraction::applyMultiCursor(const QString& source, const QVector<int>& cursors,
                                            const QString& text, QVector<int>* newCursors) {
    QString result = source;
    QVector<int> sorted = cursors;
    std::sort(sorted.begin(), sorted.end(), std::greater<int>());
    QVector<int> updated;
    for (int pos : sorted) {
        const int clamped = qBound(0, pos, result.size());
        result.insert(clamped, text);
        updated.prepend(clamped + text.size());
    }
    if (newCursors) *newCursors = updated;
    return result;
}

} // namespace paper
