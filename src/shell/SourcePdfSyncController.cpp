#include "SourcePdfSyncController.h"

#include "PdfPreview.h"
#include "SyncTexParser.h"

#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextCursor>
#include <QTextBlock>

namespace paper {

SourcePdfSyncController::SourcePdfSyncController(QPlainTextEdit* source,
                                                 PdfPreview* pdf,
                                                 SyncTexParser* synctex,
                                                 QObject* parent)
    : QObject(parent), m_source(source), m_pdf(pdf), m_synctex(synctex) {
    m_debounce.setInterval(50);
    m_debounce.setSingleShot(true);
    connect(&m_debounce, &QTimer::timeout,
            this, &SourcePdfSyncController::flushPendingSourceSync);

    if (m_source) {
        connect(m_source, &QPlainTextEdit::cursorPositionChanged,
                this, &SourcePdfSyncController::onSourceCursorOrScroll);
        if (m_source->verticalScrollBar()) {
            connect(m_source->verticalScrollBar(), &QScrollBar::valueChanged,
                    this, &SourcePdfSyncController::onSourceCursorOrScroll);
        }
    }
    if (m_pdf) {
        connect(m_pdf, &PdfPreview::sourceLocationRequested,
                this, &SourcePdfSyncController::onSourceLocationRequested);
        connect(m_pdf, &PdfPreview::currentPageChanged,
                this, &SourcePdfSyncController::onPdfScrollChanged);
    }
}

void SourcePdfSyncController::setEnabled(bool enabled) {
    m_enabled = enabled;
    if (!enabled) m_debounce.stop();
}

int SourcePdfSyncController::visibleMiddleLine() const {
    if (!m_source) return 0;
    QTextCursor top = m_source->cursorForPosition(m_source->viewport()->rect().topLeft());
    QTextCursor bottom = m_source->cursorForPosition(
        QPoint(m_source->viewport()->rect().left(),
               m_source->viewport()->rect().bottom() - 2));
    const int topLine = top.blockNumber();
    const int bottomLine = qMax(topLine, bottom.blockNumber());
    return (topLine + bottomLine) / 2 + 1; // 1-based
}

void SourcePdfSyncController::onSourceCursorOrScroll() {
    if (!m_enabled || m_applying || !m_synctex || !m_pdf) return;
    m_pendingLine = m_source ? m_source->textCursor().blockNumber() + 1 : 0;
    if (m_pendingLine <= 0) {
        m_pendingLine = visibleMiddleLine();
    }
    m_debounce.start();
}

void SourcePdfSyncController::flushPendingSourceSync() {
    if (!m_enabled || m_applying || !m_synctex || !m_pdf || m_pendingLine <= 0) return;
    const SyncPoint* point = m_synctex->forward(m_pendingLine);
    if (!point) return;
    m_applying = true;
    m_pdf->gotoPage(point->page);
    m_applying = false;
}

void SourcePdfSyncController::onPdfScrollChanged(int page) {
    if (!m_enabled || m_applying || !m_synctex || !m_source) return;
    const SyncPoint* point = m_synctex->backward(page, 0.0, 0.0);
    if (!point) return;
    m_applying = true;
    jumpSourceToLine(point->line, 1);
    m_applying = false;
}

void SourcePdfSyncController::onSourceLocationRequested(int line, int column) {
    if (!m_enabled || line <= 0 || !m_source) return;
    m_applying = true;
    jumpSourceToLine(line, column);
    m_applying = false;
}

void SourcePdfSyncController::jumpSourceToLine(int line, int column) {
    QTextCursor cursor = m_source->textCursor();
    QTextBlock block = m_source->document()->findBlockByNumber(qMax(0, line - 1));
    if (!block.isValid()) return;
    cursor.setPosition(block.position() + qMin(qMax(0, column - 1), block.length() - 1));
    m_source->setTextCursor(cursor);
    m_source->centerCursor();
}

} // namespace paper
