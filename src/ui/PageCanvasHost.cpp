#include "PageCanvasHost.h"

#include <QAbstractTextDocumentLayout>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPalette>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextDocument>

namespace paper {

PageCanvasHost::PageCanvasHost(QWidget* parent)
    : QAbstractScrollArea(parent) {
    setObjectName(QStringLiteral("wordPageCanvas"));
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    viewport()->setAutoFillBackground(true);
    QPalette pal = viewport()->palette();
    pal.setColor(QPalette::Window, QColor(QStringLiteral("#E9EDF4")));
    viewport()->setPalette(pal);
    recomputeGeometry(true);
}

void PageCanvasHost::setDocument(QTextDocument* document) {
    if (m_document == document) return;
    if (m_document) {
        disconnect(m_document, &QTextDocument::contentsChanged,
                   this, &PageCanvasHost::onDocumentChanged);
    }
    m_document = document;
    m_engine.setDocument(document);
    if (m_document) {
        connect(m_document, &QTextDocument::contentsChanged,
                this, &PageCanvasHost::onDocumentChanged);
    }
    recomputeGeometry(true);
}

void PageCanvasHost::setParams(const PageLayoutParams& params) {
    m_engine.setParams(params);
    recomputeGeometry(true);
}

void PageCanvasHost::refresh() {
    recomputeGeometry(true);
}

void PageCanvasHost::onDocumentChanged() {
    recomputeGeometry(true);
    viewport()->update();
}

void PageCanvasHost::recomputeGeometry(bool emitCount) {
    if (m_updating) return;
    m_updating = true;

    m_engine.refresh();
    const int count = m_engine.slices().size();
    const qreal pageW = m_engine.pageWidthPx();
    const qreal pageH = m_engine.pageHeightPx();
    const qreal stackH = qMax<qreal>(pageH, count * (pageH + m_pageGapPx));

    const int wantedW = qCeil(qMax<qreal>(
        viewport()->width(), pageW + m_canvasSideMarginPx * 2.0));
    const int wantedH = qCeil(qMax<qreal>(viewport()->height(), stackH));
    if (viewport()->width() != wantedW || viewport()->height() != wantedH) {
        viewport()->resize(wantedW, wantedH);
    }

    if (emitCount && count != m_pageCount) {
        m_pageCount = count;
        Q_EMIT pageCountChanged(count);
    } else {
        m_pageCount = count;
    }

    m_updating = false;
    viewport()->update();
}

void PageCanvasHost::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    recomputeGeometry(false);
}

void PageCanvasHost::paintEvent(QPaintEvent* event) {
    QAbstractScrollArea::paintEvent(event);
    if (!m_document) return;

    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.translate(-horizontalScrollBar()->value(), -verticalScrollBar()->value());

    const QVector<PageSlice> slices = m_engine.slices();
    const qreal pageW = m_engine.pageWidthPx();
    const qreal canvasW = qMax<qreal>(viewport()->width(),
                                      pageW + m_canvasSideMarginPx * 2.0);
    const qreal pageX = qMax<qreal>(0.0, (canvasW - pageW) / 2.0);

    for (int i = 0; i < slices.size(); ++i) {
        const qreal pageY = i * (m_engine.pageHeightPx() + m_pageGapPx);
        drawPage(painter, i, slices.at(i), pageX, pageY);
    }
}

void PageCanvasHost::drawPage(QPainter& painter, int pageIndex,
                              const PageSlice& slice, qreal pageX, qreal pageY) {
    const qreal pageW = m_engine.pageWidthPx();
    const qreal pageH = m_engine.pageHeightPx();
    const QRectF pageRect(pageX, pageY, pageW, pageH);

    // 纸张阴影：三层半透明矩形，避免依赖图形Effect的跨端差异。
    for (int i = 3; i >= 1; --i) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(15, 23, 42, 10 + (3 - i) * 5));
        painter.drawRect(pageRect.adjusted(-i, -i, i, i));
    }
    painter.setPen(QColor(QStringLiteral("#CBD5E1")));
    painter.setBrush(Qt::white);
    painter.drawRect(pageRect);

    const QRectF contentRect = QRectF(
        pageX + m_engine.cmToPx(m_engine.params().leftMarginCm),
        pageY + m_engine.cmToPx(m_engine.params().topMarginCm),
        m_engine.contentWidthPx(),
        m_engine.contentHeightPx());
    const QRectF headerRect = QRectF(contentRect.left(),
                                     pageY + m_engine.cmToPx(0.7),
                                     contentRect.width(),
                                     m_engine.cmToPx(0.6));
    const QRectF footerRect = QRectF(contentRect.left(),
                                     pageRect.bottom() - m_engine.cmToPx(1.0),
                                     contentRect.width(),
                                     m_engine.cmToPx(0.6));

    QFont smallFont = painter.font();
    smallFont.setPointSizeF(8.5);
    painter.setFont(smallFont);
    painter.setPen(QColor(QStringLiteral("#94A3B8")));
    painter.drawText(headerRect, Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("Thesium"));
    const QString footer = QStringLiteral("第 %1 / %2 页")
        .arg(pageIndex + 1).arg(qMax(1, m_pageCount));
    painter.drawText(footerRect, Qt::AlignHCenter | Qt::AlignVCenter, footer);
    painter.setPen(QColor(QStringLiteral("#E2E8F0")));
    painter.drawLine(QPointF(contentRect.left(), footerRect.top() - 3),
                     QPointF(contentRect.right(), footerRect.top() - 3));

    if (slice.lastBlock < slice.firstBlock) return;

    const qreal docMargin = m_document->documentMargin();
    QAbstractTextDocumentLayout::PaintContext ctx;
    ctx.palette = viewport()->palette();
    ctx.clip = QRectF(docMargin, slice.yOffset,
                      contentRect.width(), contentRect.height());
    painter.save();
    painter.setClipRect(contentRect);
    painter.translate(contentRect.left() - docMargin,
                      contentRect.top() - slice.yOffset);
    m_document->documentLayout()->draw(&painter, ctx);
    painter.restore();
}

} // namespace paper
