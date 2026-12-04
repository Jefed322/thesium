#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

struct ColumnSelection {
    int start = 0;
    int end = 0;
    QString text;
    QStringList lines;
};

/** TeXstudio 风格交互的纯逻辑层：列选、多光标、智能缩进。 */
class EditorInteraction {
public:
    static QString indentForNextLine(const QString& source, int cursorPos);
    static ColumnSelection columnSelection(const QString& source, int anchorPos, int cursorPos);
    static QString applyMultiCursor(const QString& source, const QVector<int>& cursors,
                                    const QString& text, QVector<int>* newCursors = nullptr);
};

} // namespace paper
