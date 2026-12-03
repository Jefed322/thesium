#pragma once

#include "AstNode.h"
#include "NodeEditor.h"

#include <QString>
#include <QVector>

namespace paper {

/** 表格单元格在 canonical 源码中的精确区间。 */
struct TableCellSpan {
    int row = 0;
    int col = 0;
    int start = 0;  // 源码 offset
    int end = 0;
    QString text;
};

struct TableCellParseResult {
    bool ok = false;
    QString error;
    QVector<TableCellSpan> cells;
};

/**
 * 受控表格单元格编辑：只处理简单 tabular，不触碰 Table AST 结构。
 * 遇到 \multicolumn / \multirow / 嵌套环境 / 花括号失衡时拒绝，
 * 让调用方回退到「原始 LaTeX」面板或源码视图，保证无损往返。
 */
class TableCellEdit {
public:
    static TableCellParseResult parse(const QString& source, const AstNode* tableNode);
    static NodeEdit replaceCell(const QString& source, const AstNode* tableNode,
                                int row, int col, const QString& newText);
};

} // namespace paper
