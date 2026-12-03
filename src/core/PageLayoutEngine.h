#pragma once

#include <QRectF>
#include <QSizeF>
#include <QVector>

class QTextDocument;

namespace paper {

/** 一页所覆盖的连续文本块区间；yOffset 为该页首块在文档坐标系中的 y。 */
struct PageSlice {
    int pageIndex = 0;
    int firstBlock = 0;
    int lastBlock = 0;   // 含端点
    qreal yOffset = 0.0;
};

/** 纸张参数：A4 210x297mm，边距用 cm，换算按 dpi（默认 96）。 */
struct PageLayoutParams {
    qreal pageWidthMm = 210.0;
    qreal pageHeightMm = 297.0;
    qreal leftMarginCm = 2.5;
    qreal rightMarginCm = 2.5;
    qreal topMarginCm = 2.5;
    qreal bottomMarginCm = 2.5;
    qreal headerCm = 1.25;
    qreal footerCm = 1.25;
    qreal dpi = 96.0;
};

/**
 * 纯计算分页引擎：只读 QTextDocument，不依赖任何 UI 组件。
 * 用 QAbstractTextDocumentLayout::blockBoundingRect 取得的文档坐标逐块切页，
 * 同时识别 QTextFormat::PageBreakPolicy 与手工分页符 \newpage / \f 的块。
 */
class PageLayoutEngine {
public:
    explicit PageLayoutEngine(QTextDocument* document = nullptr,
                              const PageLayoutParams& params = PageLayoutParams());

    void setDocument(QTextDocument* document);
    QTextDocument* document() const { return m_document; }
    void setParams(const PageLayoutParams& params);
    const PageLayoutParams& params() const { return m_params; }

    /** 重新计算并返回切片；调用方持有结果，引擎内部同时缓存。 */
    QVector<PageSlice> paginate() const;
    /** 强制刷新缓存（文档内容变化后调用）。 */
    void refresh();
    /** 返回最近一次计算的切片；必要时自动重算。 */
    const QVector<PageSlice>& slices();

    int pageCount();

    /** 整张纸在"分页坐标系"中的矩形：原点为 (0, pageIndex * 纸高)。 */
    QRectF pageRectFor(int pageIndex) const;
    /** 版心区域（去掉四边边距）。 */
    QRectF contentRectFor(int pageIndex) const;
    /** 页眉带：上边距内、版心之上。 */
    QRectF headerRect(int pageIndex) const;
    /** 页脚带：下边距内、版心之下。 */
    QRectF footerRect(int pageIndex) const;

    /** 某页首块在文档坐标系中的 y；非法页返回 -1。 */
    qreal yOffsetFor(int page) const;
    /** 文档块号所属页；找不到返回 -1。 */
    int pageForBlock(int blockNumber) const;

    qreal mmToPx(qreal mm) const { return mm * m_params.dpi / 25.4; }
    qreal cmToPx(qreal cm) const { return mmToPx(cm * 10.0); }
    qreal pageWidthPx() const { return mmToPx(m_params.pageWidthMm); }
    qreal pageHeightPx() const { return mmToPx(m_params.pageHeightMm); }
    qreal contentWidthPx() const;
    qreal contentHeightPx() const;

private:
    QTextDocument* m_document = nullptr;
    PageLayoutParams m_params;
    QVector<PageSlice> m_slices;
    bool m_dirty = true;
};

} // namespace paper
