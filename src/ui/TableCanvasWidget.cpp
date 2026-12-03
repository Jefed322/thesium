#include "TableCanvasWidget.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QByteArray>
#include <QDataStream>
#include <QDrag>
#include <QDropEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPoint>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTableWidgetSelectionRange>
#include <QVariant>
#include <QVBoxLayout>

#include <functional>

namespace paper {
namespace {

const char kCellMime[] = "application/x-paper-table-cell";

/** QTableWidget 子类：用自定义 MIME 记录拖拽源单元格，落点触发合并回调。 */
class GridTableWidget : public QTableWidget {
public:
    explicit GridTableWidget(QWidget* parent = nullptr) : QTableWidget(parent) {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDefaultDropAction(Qt::MoveAction);
        setSelectionBehavior(QAbstractItemView::SelectItems);
        setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    }

    std::function<void(int, int, int, int)> mergeRequested;
    std::function<void(int, int)> splitRequested;

protected:
    void startDrag(Qt::DropActions) override {
        const QModelIndex idx = currentIndex();
        if (!idx.isValid()) return;
        QByteArray payload;
        QDataStream ds(&payload, QIODevice::WriteOnly);
        ds << idx.row() << idx.column();
        const bool split = (QApplication::keyboardModifiers() & Qt::ControlModifier) != 0;
        ds << split;
        QMimeData* mime = new QMimeData;
        mime->setData(QLatin1String(kCellMime), payload);
        QDrag* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::MoveAction);
    }

    void dragEnterEvent(QDragEnterEvent* e) override {
        if (e->mimeData()->hasFormat(QLatin1String(kCellMime))) e->acceptProposedAction();
        else QTableWidget::dragEnterEvent(e);
    }

    void dragMoveEvent(QDragMoveEvent* e) override {
        if (e->mimeData()->hasFormat(QLatin1String(kCellMime))) e->acceptProposedAction();
        else QTableWidget::dragMoveEvent(e);
    }

    void dropEvent(QDropEvent* e) override {
        if (!e->mimeData()->hasFormat(QLatin1String(kCellMime))) {
            QTableWidget::dropEvent(e);
            return;
        }
        const QByteArray payload = e->mimeData()->data(QLatin1String(kCellMime));
        QDataStream ds(payload);
        int sr = 0;
        int sc = 0;
        bool split = false;
        ds >> sr >> sc >> split;
        const QModelIndex target = indexAt(e->position().toPoint());
        if (target.isValid()) {
            if (split && splitRequested) splitRequested(sr, sc);
            else if (mergeRequested) mergeRequested(sr, sc, target.row(), target.column());
        }
        e->acceptProposedAction();
    }
};

} // namespace

TableCanvasWidget::TableCanvasWidget(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);

    auto* bar = new QHBoxLayout;
    auto* mergeBtn = new QPushButton(QStringLiteral("合并单元格"), this);
    auto* splitBtn = new QPushButton(QStringLiteral("拆分单元格"), this);
    auto* addRowBtn = new QPushButton(QStringLiteral("插入行"), this);
    auto* addColBtn = new QPushButton(QStringLiteral("插入列"), this);
    auto* delRowBtn = new QPushButton(QStringLiteral("删除行"), this);
    auto* delColBtn = new QPushButton(QStringLiteral("删除列"), this);
    bar->addWidget(mergeBtn);
    bar->addWidget(splitBtn);
    bar->addWidget(addRowBtn);
    bar->addWidget(addColBtn);
    bar->addWidget(delRowBtn);
    bar->addWidget(delColBtn);
    bar->addStretch(1);
    root->addLayout(bar);

    auto* grid = new GridTableWidget(this);
    m_table = grid;
    grid->mergeRequested = [this](int r1, int c1, int r2, int c2) {
        onMergeRequested(r1, c1, r2, c2);
    };
    grid->splitRequested = [this](int r, int c) {
        setGrid(TableAst::splitCells(m_grid, r, c));
        emitChanged();
    };
    connect(m_table, &QTableWidget::cellChanged,
            this, &TableCanvasWidget::onCellChanged);
    root->addWidget(m_table);

    m_hint = new QLabel(QStringLiteral("拖拽合并，Ctrl+拖拽拆分；复杂嵌套结构请在源码中编辑"), this);
    root->addWidget(m_hint);

    connect(mergeBtn, &QPushButton::clicked, this, &TableCanvasWidget::mergeSelection);
    connect(splitBtn, &QPushButton::clicked, this, &TableCanvasWidget::splitSelection);
    connect(addRowBtn, &QPushButton::clicked, this, &TableCanvasWidget::insertRow);
    connect(addColBtn, &QPushButton::clicked, this, &TableCanvasWidget::insertColumn);
    connect(delRowBtn, &QPushButton::clicked, this, &TableCanvasWidget::removeSelectedRow);
    connect(delColBtn, &QPushButton::clicked, this, &TableCanvasWidget::removeSelectedColumn);

    rebuild();
}

void TableCanvasWidget::setGrid(const TableGrid& grid) {
    m_grid = grid;
    rebuild();
}

void TableCanvasWidget::rebuild() {
    m_rebuilding = true;
    m_table->clear();
    m_table->setRowCount(qMax(1, m_grid.rows));
    m_table->setColumnCount(qMax(1, m_grid.cols));

    for (const TableCell& c : m_grid.cells) {
        if (c.row < 0 || c.col < 0 || c.row >= m_table->rowCount()
            || c.col >= m_table->columnCount()) {
            continue;
        }
        auto* item = new QTableWidgetItem;
        if (c.nested || c.raw.contains(QStringLiteral("\\begin{"))) {
            item->setText(QStringLiteral("[嵌套表格，请在源码中编辑]"));
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            item->setToolTip(QStringLiteral("复杂嵌套结构，请在源码中编辑"));
        } else {
            item->setText(c.raw);
            item->setToolTip(c.raw);
        }
        item->setData(Qt::UserRole, QVariant::fromValue(QPoint(c.row, c.col)));
        m_table->setItem(c.row, c.col, item);
    }
    for (const TableCell& c : m_grid.cells) {
        if (c.rowSpan > 1 || c.colSpan > 1) {
            if (c.row >= 0 && c.col >= 0 && c.row < m_table->rowCount()
                && c.col < m_table->columnCount()) {
                m_table->setSpan(c.row, c.col, c.rowSpan, c.colSpan);
            }
        }
    }
    m_rebuilding = false;
}

void TableCanvasWidget::emitChanged() {
    emit gridChanged(m_grid);
}

void TableCanvasWidget::onCellChanged(int row, int column) {
    if (m_rebuilding) return;
    QTableWidgetItem* item = m_table->item(row, column);
    if (!item) return;
    for (TableCell& c : m_grid.cells) {
        if (c.row == row && c.col == column) {
            c.raw = item->text();
            emitChanged();
            return;
        }
    }
}

void TableCanvasWidget::onMergeRequested(int fromRow, int fromCol, int toRow, int toCol) {
    const int r0 = qMin(fromRow, toRow);
    const int r1 = qMax(fromRow, toRow);
    const int c0 = qMin(fromCol, toCol);
    const int c1 = qMax(fromCol, toCol);
    const TableGrid next = TableAst::mergeCells(m_grid, r0, c0, r1 - r0 + 1, c1 - c0 + 1);
    setGrid(next);
    emitChanged();
}

void TableCanvasWidget::mergeSelection() {
    const QList<QTableWidgetSelectionRange> ranges = m_table->selectedRanges();
    if (ranges.isEmpty()) return;
    int r0 = ranges.first().topRow();
    int r1 = ranges.first().bottomRow();
    int c0 = ranges.first().leftColumn();
    int c1 = ranges.first().rightColumn();
    for (const QTableWidgetSelectionRange& r : ranges) {
        r0 = qMin(r0, r.topRow());
        r1 = qMax(r1, r.bottomRow());
        c0 = qMin(c0, r.leftColumn());
        c1 = qMax(c1, r.rightColumn());
    }
    const TableGrid next = TableAst::mergeCells(m_grid, r0, c0, r1 - r0 + 1, c1 - c0 + 1);
    setGrid(next);
    emitChanged();
}

void TableCanvasWidget::splitSelection() {
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid()) return;
    const TableGrid next = TableAst::splitCells(m_grid, idx.row(), idx.column());
    setGrid(next);
    emitChanged();
}

void TableCanvasWidget::insertRow() {
    const int at = m_table->currentIndex().isValid() ? m_table->currentIndex().row() + 1 : -1;
    setGrid(TableAst::addRow(m_grid, at));
    emitChanged();
}

void TableCanvasWidget::insertColumn() {
    const int at = m_table->currentIndex().isValid() ? m_table->currentIndex().column() + 1 : -1;
    setGrid(TableAst::addColumn(m_grid, at));
    emitChanged();
}

void TableCanvasWidget::removeSelectedRow() {
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid()) return;
    setGrid(TableAst::removeRow(m_grid, idx.row()));
    emitChanged();
}

void TableCanvasWidget::removeSelectedColumn() {
    const QModelIndex idx = m_table->currentIndex();
    if (!idx.isValid()) return;
    setGrid(TableAst::removeColumn(m_grid, idx.column()));
    emitChanged();
}

} // namespace paper
