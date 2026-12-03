#pragma once

#include <QWidget>

#include <QImage>
#include <QSharedPointer>

class QPdfDocument;

namespace paper {

/**
 * 单页 PDF 渲染 widget：按设备像素比渲染并缓存，避免缩放/滚动时重复转换。
 * 点击位置以页面 pt 坐标上报，供 SyncTeX 反定位。
 */
class PdfPageWidget : public QWidget {
    Q_OBJECT
public:
    explicit PdfPageWidget(QSharedPointer<QPdfDocument> document, int page,
                           qreal scale, QWidget* parent = nullptr);

    void setScale(qreal scale);
    void setDocumentGeneration(int generation);
    void releaseCache();
    qreal scale() const { return m_scale; }
    QSize logicalSize() const;
    /** 生成低分辨率缩略图，用于侧边导航条。 */
    QImage thumbnail(int width) const;

Q_SIGNALS:
    void pageClicked(int page, QPointF pagePoint);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void ensureCache();

    QSharedPointer<QPdfDocument> m_document;
    int m_page = 1;
    qreal m_scale = 1.0;
    int m_generation = -1;
    int m_cachedGeneration = -1;
    qreal m_cachedDpr = -1;
    QSize m_cachedLogical;
    QImage m_cache;
};

} // namespace paper
