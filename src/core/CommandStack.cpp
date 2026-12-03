#include "CommandStack.h"

namespace paper {

void CommandStack::push(const QString& oldSource, const QString& newSource,
                        int pos, const QString& label) {
    m_undo.append({oldSource, newSource, pos, label});
    m_redo.clear();
}

bool CommandStack::undo(QString* outSource) {
    if (m_undo.isEmpty()) return false;
    Entry e = m_undo.takeLast();
    m_redo.append(e);
    if (outSource) *outSource = e.oldSource;
    return true;
}

bool CommandStack::redo(QString* outSource) {
    if (m_redo.isEmpty()) return false;
    Entry e = m_redo.takeLast();
    m_undo.append(e);
    if (outSource) *outSource = e.newSource;
    return true;
}

void CommandStack::clear() {
    m_undo.clear();
    m_redo.clear();
}

} // namespace paper
