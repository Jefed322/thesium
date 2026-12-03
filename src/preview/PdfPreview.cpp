#include "PdfPreview.h"
#include "PdfPageWidget.h"
#include "SyncTexParser.h"
#include "ui/Theme.h"

#include <qpdfdocument.h>

#include <QAction>
#include <QIcon>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolBar>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtMath>

namespace paper {

PdfPreview::PdfPreview(QWidget* parent)
    : QWidget(parent), m_document(new QPdfDocument) {
    setObjectName(QStringLiteral("pdfPreview"));
    setMinimumSize(320, 400);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_toolbar = new QToolBar(this);
    m_toolbar->setObjectName(QStringLiteral("pdfToolbar"));
    m_toolbar->setMovable(false);
    m_toolbar->setIconSize(QSize(16, 16));

    QAction* first = m_toolbar->addAction(QStringLiteral("|<<"));
    QAction* prev = m_toolbar->addAction(QStringLiteral("<"));
    m_pageLabel = new QLabel(this);
    m_pageLabel->setObjectName(QStringLiteral("pdfPageLabel"));
    m_pageLabel->setMinimumWidth(60);
    m_pageLabel->setAlignment(Qt::AlignCenter);
    m_toolbar->addWidget(m_pageLabel);
    m_pageSpin = new QSpinBox(this);
    m_pageSpin->setObjectName(QStringLiteral("pdfPageSpin"));
    m_pageSpin->setMinimum(1);
    m_pageSpin->setMaximum(1);
    m_pageSpin->setToolTip(QStringLiteral("输入页码跳转"));
    m_toolbar->addWidget(m_pageSpin);
    QAction* next = m_toolbar->addAction(QStringLiteral(">"));
    QAction* last = m_toolbar->addAction(QStringLiteral(">>|"));
    m_toolbar->addSeparator();
    QAction* zoomOut = m_toolbar->addAction(QStringLiteral("−"));
    QAction* zoomIn = m_toolbar->addAction(QStringLiteral("+"));
    QAction* fitPage = m_toolbar->addAction(QStringLiteral("整页"));
    QAction* fitWidth = m_toolbar->addAction(QStringLiteral("适宽"));
    root->addWidget(m_toolbar);

    connect(first, &QAction::triggered, this, [this]() { gotoPage(1); });
    connect(prev, &QAction::triggered, this, &PdfPreview::prevPage);
    connect(next, &QAction::triggered, this, &PdfPreview::nextPage);
    connect(last, &QAction::triggered, this, [this]() { gotoPage(pageCount()); });
    connect(zoomOut, &QAction::triggered, this, &PdfPreview::zoomOut);
    connect(zoomIn, &QAction::triggered, this, &PdfPreview::zoomIn);
    connect(fitPage, &QAction::triggered, this, &PdfPreview::fitPage);
    connect(fitWidth, &QAction::triggered, this, &PdfPreview::fitWidth);
    connect(m_pageSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int page) { gotoPage(page); });

    m_rootLayout = new QHBoxLayout;
    m_rootLayout->setContentsMargins(0, 0, 0, 0);
    m_rootLayout->setSpacing(0);

    // 左侧缩略图导航条
    m_thumbPanel = new QWidget(this);
    m_thumbPanel->setObjectName(QStringLiteral("pdfThumbnails"));
    m_thumbPanel->setFixedWidth(64);
    m_thumbLayout = new QVBoxLayout(m_thumbPanel);
    m_thumbLayout->setContentsMargins(4, 6, 2, 6);
    m_thumbLayout->setSpacing(6);
    m_thumbLayout->addStretch(1);
    m_thumbPanel->hide();
    m_rootLayout->addWidget(m_thumbPanel);

    // 连续滚动区域
    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("pdfScrollArea"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_pagesHost = new QWidget(m_scroll);
    m_pagesHost->setObjectName(QStringLiteral("pdfPagesHost"));
    m_pagesLayout = new QVBoxLayout(m_pagesHost);
    m_pagesLayout->setContentsMargins(16, 12, 16, 12);
    m_pagesLayout->setSpacing(18);
    m_pagesLayout->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_scroll->setWidget(m_pagesHost);
    m_rootLayout->addWidget(m_scroll, 1);
    root->addLayout(m_rootLayout, 1);

    connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this]() { onScrollChanged(); });
}

PdfPreview::~PdfPreview() = default;

bool PdfPreview::loadPdf(const QString& path) {
    const auto err = m_document->load(path);
    if (err != QPdfDocument::Error::None) return false;
    ++m_generation;
    m_currentPage = 1;
    m_zoom = 1.0;
    m_fitWidth = false;
    m_needsInitialScale = true;
    rebuildPages();
    resetToStart();
    updateToolbar();
    return true;
}

void PdfPreview::setSyncTex(SyncTexParser* parser) { m_synctex = parser; }

int PdfPreview::pageCount() const { return m_document->pageCount(); }

qreal PdfPreview::pageScale() const {
    if (m_document->pageCount() <= 0) return 1.0;
    const QSizeF pt = m_document->pagePointSize(1);
    if (pt.isEmpty()) return 1.0;
    const int availW = qMax(120, m_scroll ? m_scroll->viewport()->width() - 32 : width() - 32);
    const qreal base = m_fitWidth ? qreal(availW) / pt.width()
                                  : qMin(qreal(availW) / pt.width(), 1.25);
    return qBound(0.05, base * m_zoom, 12.0);
}

void PdfPreview::rebuildPages() {
    // 清空旧页
    while (m_pagesLayout->count() > 0) {
        QLayoutItem* item = m_pagesLayout->takeAt(0);
        if (item->widget()) delete item->widget();
        delete item;
    }
    m_pages.clear();
    while (m_thumbLayout->count() > 1) { // 保留末尾 stretch
        QLayoutItem* item = m_thumbLayout->takeAt(0);
        if (item->widget()) delete item->widget();
        delete item;
    }

    const qreal scale = pageScale();
    const int count = pageCount();
    for (int i = 1; i <= count; ++i) {
        auto* page = new PdfPageWidget(m_document, i, scale, m_pagesHost);
        page->setObjectName(QStringLiteral("pdfPage_%1").arg(i));
        connect(page, &PdfPageWidget::pageClicked, this, &PdfPreview::onPageClicked);
        m_pagesLayout->addWidget(page, 0, Qt::AlignHCenter);
        m_pages.append(page);
    }
    updateThumbnails();
    m_thumbPanel->setVisible(count > 1);
    m_scroll->verticalScrollBar()->setValue(0);
    onScrollChanged();
}

void PdfPreview::updateThumbnails() {
    for (int i = 0; i < m_pages.size(); ++i) {
        auto* btn = new QToolButton(m_thumbPanel);
        btn->setObjectName(QStringLiteral("pdfThumb_%1").arg(i + 1));
        btn->setToolTip(QStringLiteral("第 %1 页").arg(i + 1));
        const QImage thumb = m_pages.at(i)->thumbnail(44);
        if (!thumb.isNull()) {
            btn->setIcon(QIcon(QPixmap::fromImage(thumb)));
            btn->setIconSize(QSize(44, qMax(24, qMin(72, thumb.height()))));
        } else {
            btn->setText(QString::number(i + 1));
        }
        btn->setCheckable(true);
        btn->setFixedSize(52, qMax(38, btn->iconSize().height() + 6));
        btn->setProperty("page", i + 1);
        connect(btn, &QToolButton::clicked, this,
                [this, i]() { gotoPage(i + 1); });
        m_thumbLayout->insertWidget(i, btn);
    }
}

void PdfPreview::applyScale() {
    const qreal scale = pageScale();
    for (PdfPageWidget* page : m_pages) page->setScale(scale);
    onScrollChanged();
}

void PdfPreview::setZoom(qreal z) {
    const qreal next = qBound(0.25, z, 8.0);
    if (qFuzzyCompare(m_zoom, next)) return;
    m_zoom = next;
    applyScale();
    updateToolbar();
}

void PdfPreview::zoomIn() { setZoom(m_zoom * 1.25); }
void PdfPreview::zoomOut() { setZoom(m_zoom / 1.25); }

void PdfPreview::fitPage() {
    m_fitWidth = false;
    m_zoom = 1.0;
    applyScale();
    updateToolbar();
}

void PdfPreview::fitWidth() {
    m_fitWidth = true;
    m_zoom = 1.0;
    applyScale();
    updateToolbar();
}

void PdfPreview::gotoPage(int page) {
    const int n = pageCount();
    if (n <= 0) return;
    m_currentPage = qBound(1, page, n);
    if (m_currentPage - 1 < m_pages.size() && m_pages.at(m_currentPage - 1)) {
        PdfPageWidget* target = m_pages.at(m_currentPage - 1);
        const QPoint pos = target->mapTo(m_pagesHost, QPoint(0, 0));
        m_updatingScroll = true;
        m_scroll->verticalScrollBar()->setValue(qMax(0, pos.y() - 12));
        m_updatingScroll = false;
    }
    updateToolbar();
    Q_EMIT currentPageChanged(m_currentPage);
}

void PdfPreview::nextPage() { gotoPage(m_currentPage + 1); }
void PdfPreview::prevPage() { gotoPage(m_currentPage - 1); }

void PdfPreview::resetToStart() {
    m_currentPage = 1;
    if (m_scroll) {
        QScrollBar* bar = m_scroll->verticalScrollBar();
        const QSignalBlocker block(bar);
        m_updatingScroll = true;
        bar->setValue(0);
        bar->setSliderPosition(0);
        m_updatingScroll = false;
    }
    updateToolbar();
    Q_EMIT currentPageChanged(1);

    // 工作面板刚显示、页面刚重建时，布局可能在本帧之后才稳定；
    // 再复位一次，避免滚动条被保留在上一份PDF的位置而看不到第1页。
    QTimer::singleShot(0, this, [this]() {
        if (!m_scroll) return;
        QScrollBar* bar = m_scroll->verticalScrollBar();
        const QSignalBlocker block(bar);
        m_updatingScroll = true;
        bar->setValue(0);
        bar->setSliderPosition(0);
        m_updatingScroll = false;
        m_currentPage = 1;
        updateToolbar();
    });
}

void PdfPreview::updateToolbar() {
    const int n = pageCount();
    m_pageLabel->setText(QStringLiteral("%1 / %2")
                             .arg(n > 0 ? m_currentPage : 0).arg(n));
    const QSignalBlocker block(m_pageSpin);
    m_pageSpin->setMaximum(qMax(1, n));
    m_pageSpin->setValue(n > 0 ? m_currentPage : 1);
}

void PdfPreview::onScrollChanged() {
    if (pageCount() <= 0 || m_pages.isEmpty()) return;
    // viewport 与 pagesHost 无直接父子关系，用 scrollBar 值推算视口中心（host 坐标）。
    const int centerY = m_scroll->verticalScrollBar()->value()
                        + m_scroll->viewport()->height() / 2;
    int best = 1;
    int bestDist = INT_MAX;
    for (int i = 0; i < m_pages.size(); ++i) {
        const QPoint pos = m_pages.at(i)->mapTo(m_pagesHost, QPoint(0, 0));
        const int pageCenter = pos.y() + m_pages.at(i)->height() / 2;
        const int dist = qAbs(pageCenter - centerY);
        if (dist < bestDist) {
            bestDist = dist;
            best = i + 1;
        }
    }
    if (best != m_currentPage) {
        m_currentPage = best;
        updateToolbar();
        Q_EMIT currentPageChanged(m_currentPage);
    }
    // 缩略图当前页高亮
    for (int i = 0; i < m_thumbLayout->count(); ++i) {
        if (auto* btn = qobject_cast<QToolButton*>(m_thumbLayout->itemAt(i)->widget())) {
            const QSignalBlocker b(btn);
            btn->setChecked(btn->property("page").toInt() == m_currentPage);
        }
    }
}

void PdfPreview::onPageClicked(int page, QPointF point) {
    m_currentPage = page;
    updateToolbar();
    if (!m_synctex) return;
    if (const SyncPoint* pt = m_synctex->backward(page, point.x(), point.y())) {
        Q_EMIT sourceLocationRequested(pt->line, 1);
    }
}

void PdfPreview::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier) {
        const qreal steps = event->angleDelta().y() / 120.0;
        setZoom(m_zoom * qPow(1.2, steps));
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void PdfPreview::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (m_scroll && !m_pages.isEmpty() && (m_fitWidth || m_needsInitialScale)) {
        applyScale();
        m_needsInitialScale = false;
    }
}

} // namespace paper
