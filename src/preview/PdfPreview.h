#pragma once

#include <QWidget>

#include <QSharedPointer>
#include <QVector>

class QHBoxLayout;
class QLabel;
class QScrollArea;
class QSpinBox;
class QToolBar;
class QVBoxLayout;
class QPdfDocument;

namespace paper {

class PdfPageWidget;
class SyncTexParser;
struct SyncPoint;

/**
 * PDF 预览：连续滚动多页 + DPR 高清渲染 + 页面导航（跳页输入框 + 缩略图条）。
 * 点击任意页触发 SyncTeX 反向定位；Ctrl+滚轮缩放，普通滚轮连续滚动。
 */
class PdfPreview : public QWidget {
    Q_OBJECT
public:
    explicit PdfPreview(QWidget* parent = nullptr);
    ~PdfPreview() override;

    bool loadPdf(const QString& path);
    void setSyncTex(SyncTexParser* parser);
    int pageCount() const;
    int currentPage() const { return m_currentPage; }

Q_SIGNALS:
    /** 点击 PDF 某位置，反向定位到源码行列（1-based）。 */
    void sourceLocationRequested(int line, int column);
    void currentPageChanged(int page);

public slots:
    void gotoPage(int page);
    void nextPage();
    void prevPage();
    /** 载入新 PDF 后回到第一页顶端；延迟一帧再复位以抵御布局重算。 */
    void resetToStart();
    void zoomIn();
    void zoomOut();
    void fitPage();
    void fitWidth();

protected:
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void rebuildPages();
    void applyScale();
    void setZoom(qreal z);
    void updateToolbar();
    void onScrollChanged();
    void onPageClicked(int page, QPointF point);
    void updateThumbnails();
    qreal pageScale() const;

    QSharedPointer<QPdfDocument> m_document;
    SyncTexParser* m_synctex = nullptr;
    QToolBar* m_toolbar = nullptr;
    QLabel* m_pageLabel = nullptr;
    QSpinBox* m_pageSpin = nullptr;
    QScrollArea* m_scroll = nullptr;
    QWidget* m_pagesHost = nullptr;
    QVBoxLayout* m_pagesLayout = nullptr;
    QWidget* m_thumbPanel = nullptr;
    QVBoxLayout* m_thumbLayout = nullptr;
    QHBoxLayout* m_rootLayout = nullptr;

    QVector<PdfPageWidget*> m_pages;
    int m_generation = 0;
    int m_currentPage = 1;
    qreal m_zoom = 1.0;
    bool m_fitWidth = false;
    bool m_needsInitialScale = false;  // 首次显示时视口尺寸未就绪，需重算缩放
    bool m_updatingScroll = false;
};

} // namespace paper
