#pragma once

#include <QAbstractScrollArea>

#include "PageLayoutEngine.h"

class QPaintEvent;
class QResizeEvent;
class QTextDocument;

namespace paper {

/**
 * Word 分页画布：按 PageLayoutEngine 的切片逐页绘制文档，带页眉/页脚/页码。
 *
 * 这是只读渲染画布，不拥有 QTextDocument；编辑仍由 VisualEditor 的单一实例承担，
 * 因此不会破坏 SourceMap 的位置映射。编辑内容与画布共用同一文档指针，
 * 文档变化时自动重新分页。
 */
class PageCanvasHost : public QAbstractScrollArea {
    Q_OBJECT

public:
    explicit PageCanvasHost(QWidget* parent = nullptr);

    void setDocument(QTextDocument* document);
    QTextDocument* document() const { return m_document; }

    void setParams(const PageLayoutParams& params);
    const PageLayoutParams& params() const { return m_engine.params(); }

    /** 强制重算分页与画布尺寸。 */
    void refresh();
    int pageCount() const { return m_pageCount; }

Q_SIGNALS:
    void pageCountChanged(int count);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void onDocumentChanged();
    void recomputeGeometry(bool emitCount);
    void drawPage(QPainter& painter, int pageIndex, const PageSlice& slice,
                  qreal pageX, qreal pageY);

    QTextDocument* m_document = nullptr;
    PageLayoutEngine m_engine;
    int m_pageCount = 0;
    qreal m_pageGapPx = 24.0;
    qreal m_canvasSideMarginPx = 32.0;
    bool m_updating = false;
};

} // namespace paper
