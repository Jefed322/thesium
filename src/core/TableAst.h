#pragma once

#include <QString>
#include <QVector>
#include <QMetaType>

namespace paper {

/**
 * 一个表格单元格。sourceRange 为在 canonical 源码中的 [start, end)；
 * raw 是该区间内的逐字节原文，未修改的单元格必须原样写回。
 * leading 记录该单元格前的分隔符/横线原文（&、\\、\hline、booktabs 规则等）。
 */
struct TableCell {
    int row = 0;
    int col = 0;
    int rowSpan = 1;
    int colSpan = 1;
    int sourceRange[2] = {0, 0};
    QString raw;
    bool nested = false;
    QString leading;
};

/**
 * tabular 表格的结构化视图。raw 是整段表格原文，作为无法解析时的逃生通道；
 * prelude/epilogue 与每个单元格的 leading/raw 共同构成无损重建模板。
 */
struct TableGrid {
    int rows = 0;
    int cols = 0;
    QVector<TableCell> cells;
    int tableStart = 0;
    int tableEnd = 0;
    QString colSpec;             // 含花括号的列格式，例如 "{c|c}"
    bool hasMultiSpan = false;   // 出现 \multicolumn / \multirow
    bool hasBooktabs = false;    // 出现 \toprule / \midrule / \bottomrule / \cmidrule
    bool hasUnsupported = false; // 无法结构化编辑，必须保留 raw 并在源码中修改
    QString raw;                 // 整段表格原文（逃生）
    QString prelude;             // \begin{tabular} 到首个单元格
    QString epilogue;            // 末个单元格到 \end{tabular}
    bool layoutDirty = false;    // 结构被修改，序列化时重建骨架
};

/** 表格 AST：解析、无损序列化与受控结构编辑。 */
class TableAst {
public:
    static TableGrid parse(const QString& source, int start, int end);
    static QString toLatex(const TableGrid& grid);

    static TableGrid replaceCell(const TableGrid& grid, int row, int col,
                                 const QString& newText);
    static TableGrid mergeCells(const TableGrid& grid, int row, int col,
                                int rowSpan, int colSpan);
    static TableGrid splitCells(const TableGrid& grid, int row, int col);
    static TableGrid addRow(const TableGrid& grid, int atRow = -1);
    static TableGrid addColumn(const TableGrid& grid, int atCol = -1);
    static TableGrid removeRow(const TableGrid& grid, int row);
    static TableGrid removeColumn(const TableGrid& grid, int col);
};

// 同名自由函数，便于不写类名直接调用。
TableGrid parse(const QString& source, int start, int end);
QString toLatex(const TableGrid& grid);
TableGrid replaceCell(const TableGrid& grid, int row, int col, const QString& newText);
TableGrid mergeCells(const TableGrid& grid, int row, int col, int rowSpan, int colSpan);
TableGrid splitCells(const TableGrid& grid, int row, int col);
TableGrid addRow(const TableGrid& grid, int atRow = -1);
TableGrid addColumn(const TableGrid& grid, int atCol = -1);
TableGrid removeRow(const TableGrid& grid, int row);
TableGrid removeColumn(const TableGrid& grid, int col);

} // namespace paper

Q_DECLARE_METATYPE(paper::TableCell)
Q_DECLARE_METATYPE(paper::TableGrid)
