#include "PageLayoutEngine.h"

#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFormat>

#include <algorithm>

namespace paper {

namespace {

/** Qt 6 用 QTextFormat::PageBreakPolicy 表达强制分页；兼容旧版布尔值写法。 */
bool hasExplicitBreak(int propertyValue) {
    const int before = QTextFormat::PageBreak_AlwaysBefore;
    return (propertyValue & before) != 0 || propertyValue == 1;
}

/** 块格式或块内任一字符格式带有分页属性时，视为强制另起一页。 */
bool blockStartsNewPage(const QTextBlock& block) {
    if (hasExplicitBreak(block.blockFormat()
                             .property(QTextFormat::PageBreakPolicy).toInt())) {
        return true;
    }
    for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
        const int value = it.fragment().charFormat()
                              .property(QTextFormat::PageBreakPolicy).toInt();
        if (hasExplicitBreak(value)) return true;
    }
    // 富文本里粘贴进来的软分页符（FormFeed）也按分页处理。
    return block.text().contains(QChar(0x0C));
}

} // namespace

PageLayoutEngine::PageLayoutEngine(QTextDocument* document,
                                   const PageLayoutParams& params)
    : m_document(document), m_params(params) {}

void PageLayoutEngine::setDocument(QTextDocument* document) {
    m_document = document;
    m_dirty = true;
}

void PageLayoutEngine::setParams(const PageLayoutParams& params) {
    m_params = params;
    m_dirty = true;
}

qreal PageLayoutEngine::contentWidthPx() const {
    return qMax<qreal>(0.0, pageWidthPx() - cmToPx(m_params.leftMarginCm)
                              - cmToPx(m_params.rightMarginCm));
}

qreal PageLayoutEngine::contentHeightPx() const {
    return qMax<qreal>(0.0, pageHeightPx() - cmToPx(m_params.topMarginCm)
                              - cmToPx(m_params.bottomMarginCm));
}

QVector<PageSlice> PageLayoutEngine::paginate() const {
    QVector<PageSlice> result;
    if (!m_document) return result;

    // 触发一次布局，保证 blockBoundingRect 返回的是有效值。
    (void)m_document->size();

    const qreal limit = contentHeightPx();
    if (limit <= 0.0) return result;

    PageSlice current;
    current.pageIndex = 0;
    current.firstBlock = 0;
    current.lastBlock = -1;

    int blockNumber = 0;
    qreal pageFloor = 0.0;
    for (QTextBlock block = m_document->firstBlock(); block.isValid();
         block = block.next(), ++blockNumber) {
        const QRectF rect = m_document->documentLayout()->blockBoundingRect(block);
        const qreal top = rect.top();
        const qreal bottom = rect.bottom();
        const bool force = blockStartsNewPage(block);
        const bool overflow = current.lastBlock >= current.firstBlock &&
                              bottom > pageFloor + limit + 0.5;

        if (force || overflow) {
            if (current.lastBlock >= current.firstBlock) result.append(current);
            const int nextIndex = current.pageIndex + 1;
            current = PageSlice();
            current.pageIndex = nextIndex;
            current.firstBlock = blockNumber;
            current.yOffset = qMax<qreal>(0.0, top);
            pageFloor = top;
        } else if (current.lastBlock < current.firstBlock) {
            current.yOffset = qMax<qreal>(0.0, top);
            pageFloor = top;
        }

        current.lastBlock = blockNumber;
    }

    if (current.lastBlock >= current.firstBlock) result.append(current);
    return result;
}

void PageLayoutEngine::refresh() {
    m_slices = paginate();
    m_dirty = false;
}

const QVector<PageSlice>& PageLayoutEngine::slices() {
    if (m_dirty) refresh();
    return m_slices;
}

int PageLayoutEngine::pageCount() {
    return slices().size();
}

QRectF PageLayoutEngine::pageRectFor(int pageIndex) const {
    if (pageIndex < 0) return QRectF();
    return QRectF(0.0, pageIndex * pageHeightPx(), pageWidthPx(), pageHeightPx());
}

QRectF PageLayoutEngine::contentRectFor(int pageIndex) const {
    const QRectF page = pageRectFor(pageIndex);
    if (page.isEmpty()) return QRectF();
    return QRectF(page.left() + cmToPx(m_params.leftMarginCm),
                  page.top() + cmToPx(m_params.topMarginCm),
                  contentWidthPx(), contentHeightPx());
}

QRectF PageLayoutEngine::headerRect(int pageIndex) const {
    const QRectF content = contentRectFor(pageIndex);
    if (content.isEmpty()) return QRectF();
    const qreal height = cmToPx(m_params.headerCm);
    const qreal top = qMax<qreal>(pageRectFor(pageIndex).top(),
                                  content.top() - height);
    return QRectF(content.left(), top, content.width(), height);
}

QRectF PageLayoutEngine::footerRect(int pageIndex) const {
    const QRectF content = contentRectFor(pageIndex);
    if (content.isEmpty()) return QRectF();
    const qreal height = cmToPx(m_params.footerCm);
    const qreal top = qMin<qreal>(content.bottom(),
                                  pageRectFor(pageIndex).bottom()
                                      - cmToPx(m_params.bottomMarginCm));
    return QRectF(content.left(), top, content.width(), height);
}

qreal PageLayoutEngine::yOffsetFor(int page) const {
    if (page < 0 || page >= m_slices.size()) return -1.0;
    return m_slices.at(page).yOffset;
}

int PageLayoutEngine::pageForBlock(int blockNumber) const {
    for (const PageSlice& slice : m_slices) {
        if (blockNumber >= slice.firstBlock && blockNumber <= slice.lastBlock) {
            return slice.pageIndex;
        }
    }
    return -1;
}

} // namespace paper
