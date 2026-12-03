#pragma once

#include <QWidget>

#include "TableAst.h"

class QHBoxLayout;
class QLabel;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

namespace paper {

/**
 * 表格结构化编辑画布：以 QTableWidget 网格显示 TableGrid。
 * 支持拖拽合并、按钮拆分/增删行列、双击编辑单元格；
 * 嵌套或无法结构化的单元格显示占位并提示在源码中编辑。
 */
class TableCanvasWidget : public QWidget {
    Q_OBJECT

public:
    explicit TableCanvasWidget(QWidget* parent = nullptr);

    TableGrid getGrid() const { return m_grid; }
    void setGrid(const TableGrid& grid);

signals:
    void gridChanged(const TableGrid& grid);

private slots:
    void onCellChanged(int row, int column);
    void onMergeRequested(int fromRow, int fromCol, int toRow, int toCol);
    void mergeSelection();
    void splitSelection();
    void insertRow();
    void insertColumn();
    void removeSelectedRow();
    void removeSelectedColumn();

private:
    void rebuild();
    void emitChanged();

    TableGrid m_grid;
    QTableWidget* m_table = nullptr;
    QLabel* m_hint = nullptr;
    bool m_rebuilding = false;
};

} // namespace paper
