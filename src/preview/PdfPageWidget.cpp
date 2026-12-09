#include "PdfPageWidget.h"

#include <QEvent>
#include <qpdfdocument.h>

#include <QMouseEvent>
#include <QPainter>

namespace paper {

PdfPageWidget::PdfPageWidget(QSharedPointer<QPdfDocument> document, int page,
                             qreal scale, QWidget* parent)
    : QWidget(parent), m_document(std::move(document)), m_page(page), m_scale(scale) {
    setObjectName(QStringLiteral("pdfPageWidget"));
    setMouseTracking(true);
    setCursor(Qt::IBeamCursor);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    const QSize size = logicalSize();
    if (size.isValid() && size.width() > 0 && size.height() > 0) setFixedSize(size);
}

QSize PdfPageWidget::logicalSize() const {
    if (!m_document || m_page < 1 || m_page > m_document->pageCount()) return QSize();
    // QPdfDocument 的页面索引是 0-based；预览对外仍使用 1-based 页码。
    const int docPage = m_page - 1;
    QSizeF pt = m_document->pagePointSize(docPage);
    if (pt.isEmpty() && docPage != 0) pt = m_document->pagePointSize(0); // 兜底：个别页元数据缺失
    if (pt.isEmpty()) return QSize();
    return QSize(qMax(1, qRound(pt.width() * m_scale)),
                 qMax(1, qRound(pt.height() * m_scale)));
}

QImage PdfPageWidget::thumbnail(int width) const {
    if (!m_document || m_page < 1 || m_page > m_document->pageCount()) return QImage();
    const int docPage = m_page - 1;
    QSizeF pt = m_document->pagePointSize(docPage);
    if (pt.isEmpty() && docPage != 0) pt = m_document->pagePointSize(0);
    if (pt.isEmpty()) return QImage();
    const int h = qMax(1, qRound(width * pt.height() / pt.width()));
    return m_document->render(docPage, QSize(width, h));
}

void PdfPageWidget::setScale(qreal scale) {
    if (qFuzzyCompare(m_scale, scale)) return;
    m_scale = scale;
    m_cache = QImage();
    m_cachedDpr = -1;
    const QSize size = logicalSize();
    if (size.isValid() && size.width() > 0 && size.height() > 0) {
        setFixedSize(size);
        updateGeometry();
    }
    update();
}

void PdfPageWidget::setDocumentGeneration(int generation) {
    m_generation = generation;
    releaseCache();
    const QSize size = logicalSize();
    if (size.isValid() && size.width() > 0 && size.height() > 0) setFixedSize(size);
    update();
}

void PdfPageWidget::releaseCache() {
    m_cache = QImage();
    m_cachedDpr = -1;
}

void PdfPageWidget::ensureCache() {
    const qreal dpr = devicePixelRatioF();
    const QSize logical = logicalSize();
    if (logical.isEmpty() || !m_document) return;
    if (!m_cache.isNull() && m_cachedGeneration == m_generation
        && qFuzzyCompare(m_cachedDpr, dpr) && m_cachedLogical == logical) return;

    const QSize pixels(qMax(1, qRound(logical.width() * dpr)),
                       qMax(1, qRound(logical.height() * dpr)));
    QImage img = m_document->render(m_page - 1, pixels);
    if (img.isNull()) return;
    img.setDevicePixelRatio(dpr);
    m_cache = img;
    m_cachedDpr = dpr;
    m_cachedLogical = logical;
    m_cachedGeneration = m_generation;
}

void PdfPageWidget::paintEvent(QPaintEvent* event) {
    QWidget::paintEvent(event);
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    ensureCache();
    if (m_cache.isNull()) return;
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(QRect(QPoint(0, 0), m_cachedLogical), m_cache);
}

void PdfPageWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || m_scale <= 0) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const QPointF pt(event->position().x() / m_scale, event->position().y() / m_scale);
    Q_EMIT pageClicked(m_page, pt);
    QWidget::mouseReleaseEvent(event);
}

void PdfPageWidget::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::DevicePixelRatioChange) releaseCache();
}

} // namespace paper
