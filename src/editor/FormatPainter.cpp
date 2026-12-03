#include "FormatPainter.h"

namespace paper {

FormatPainter::FormatPainter(QObject* parent) : QObject(parent) {}

void FormatPainter::setState(State state) {
    if (m_state == state) return;
    m_state = state;
    Q_EMIT stateChanged(state);
}

void FormatPainter::capture(const QTextCharFormat& charFormat,
                            const QTextBlockFormat& blockFormat) {
    m_charFormat = charFormat;
    m_blockFormat = blockFormat;
    m_hasCapture = true;
    setState(State::Idle);
}

void FormatPainter::arm() {
    if (!m_hasCapture) return;
    setState(State::Armed);
}

void FormatPainter::armKeep() {
    m_keepAfterApply = true;
    arm();
}

bool FormatPainter::apply(QTextCharFormat& outCharFormat,
                          QTextBlockFormat& outBlockFormat) {
    if (!m_hasCapture || m_state != State::Armed) return false;

    outCharFormat = m_charFormat;
    outBlockFormat = m_blockFormat;
    Q_EMIT applied();

    if (!m_keepAfterApply) setState(State::Idle);
    return true;
}

void FormatPainter::cancel() {
    if (m_state == State::Idle && !m_hasCapture) return;
    setState(State::Idle);
    Q_EMIT cancelled();
}

} // namespace paper
