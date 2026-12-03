#pragma once

#include <QString>
#include <QVector>

namespace paper {

/** 统一命令栈：作用于源码，跨模式切换后仍连续。 */
class CommandStack {
public:
    struct Entry {
        QString oldSource;
        QString newSource;
        int pos = 0;
        QString label;
    };

    void push(const QString& oldSource, const QString& newSource,
              int pos, const QString& label);
    bool undo(QString* outSource = nullptr);
    bool redo(QString* outSource = nullptr);
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    void clear();

private:
    QVector<Entry> m_undo;
    QVector<Entry> m_redo;
};

} // namespace paper
