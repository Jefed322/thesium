#include "TableCellEdit.h"

namespace paper {
namespace {

bool isEscapedAt(const QString& source, int i) {
    int slashes = 0;
    for (int p = i - 1; p >= 0 && source.at(p) == QLatin1Char('\\'); --p) ++slashes;
    return slashes % 2 == 1;
}

QString escapeCellText(const QString& text) {
    QString out;
    out.reserve(text.size());
    int depth = 0;
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < text.size()) {
            out.append(ch);
            out.append(text.at(++i));
        } else if (ch == QLatin1Char('{')) {
            ++depth;
            out.append(ch);
        } else if (ch == QLatin1Char('}') && depth > 0) {
            --depth;
            out.append(ch);
        } else if (ch == QLatin1Char('&') || ch == QLatin1Char('}')) {
            out.append(QLatin1Char('\\'));
            out.append(ch);
        } else {
            out.append(ch);
        }
    }
    return out;
}

} // namespace

TableCellParseResult TableCellEdit::parse(const QString& source, const AstNode* tableNode) {
    TableCellParseResult result;
    if (!tableNode || tableNode->type != NodeType::Table) {
        result.error = QStringLiteral("当前节点不是表格");
        return result;
    }
    const int from = qMax(0, tableNode->start);
    const int to = qMin(source.size(), tableNode->end);
    const QString full = source.mid(from, to - from);
    const QString beginTag = QStringLiteral("\\begin{tabular}");
    const QString endTag = QStringLiteral("\\end{tabular}");
    const int beginAt = full.indexOf(beginTag);
    const int endAt = full.lastIndexOf(endTag);
    if (beginAt < 0 || endAt < beginAt) {
        result.error = QStringLiteral("未找到完整的 tabular 环境");
        return result;
    }
    if (full.contains(QStringLiteral("\\multicolumn"))
        || full.contains(QStringLiteral("\\multirow"))
        || full.mid(beginAt + beginTag.size(), endAt - beginAt - beginTag.size())
                 .contains(QStringLiteral("\\begin{"))) {
        result.error = QStringLiteral("合并单元格或嵌套环境不支持可视化编辑，请在源码中修改");
        return result;
    }

    // 跳过可选 [pos] 与列格式 {...}，定位第一个单元格内容。
    int i = beginAt + beginTag.size();
    auto skipGroup = [&](QChar open, QChar close) -> bool {
        if (i >= full.size() || full.at(i) != open) return false;
        int depth = 0;
        for (; i < full.size(); ++i) {
            if (full.at(i) == QLatin1Char('\\')) { ++i; continue; }
            if (full.at(i) == open) ++depth;
            else if (full.at(i) == close && --depth == 0) { ++i; return true; }
        }
        return false;
    };
    while (i < full.size() && full.at(i).isSpace()) ++i;
    if (i < full.size() && full.at(i) == QLatin1Char('[')) {
        if (!skipGroup(QLatin1Char('['), QLatin1Char(']'))) {
            result.error = QStringLiteral("表格可选参数花括号不匹配");
            return result;
        }
    }
    while (i < full.size() && full.at(i).isSpace()) ++i;
    if (!skipGroup(QLatin1Char('{'), QLatin1Char('}'))) {
        result.error = QStringLiteral("表格列格式花括号不匹配");
        return result;
    }

    int row = 0;
    int col = 0;
    int cellStart = i;
    int braces = 0;
    for (; i < endAt; ++i) {
        const QChar ch = full.at(i);
        if (ch == QLatin1Char('\\')) {
            if (i + 1 < endAt && full.at(i + 1) == QLatin1Char('\\') && braces == 0) {
                result.cells.append({row, col, from + cellStart, from + i,
                                     source.mid(from + cellStart, i - cellStart)});
                ++row;
                col = 0;
                cellStart = i + 2;
                ++i;
                continue;
            }
            ++i; // 转义字符整体跳过
            continue;
        }
        if (ch == QLatin1Char('{')) { ++braces; continue; }
        if (ch == QLatin1Char('}')) {
            if (--braces < 0) {
                result.error = QStringLiteral("表格花括号不匹配");
                return result;
            }
            continue;
        }
        if (braces == 0 && ch == QLatin1Char('&')) {
            result.cells.append({row, col, from + cellStart, from + i,
                                 source.mid(from + cellStart, i - cellStart)});
            ++col;
            cellStart = i + 1;
        }
    }
    if (braces != 0) {
        result.error = QStringLiteral("表格花括号不匹配");
        return result;
    }
    result.cells.append({row, col, from + cellStart, from + endAt,
                         source.mid(from + cellStart, endAt - cellStart)});
    if (result.cells.isEmpty()) {
        result.error = QStringLiteral("未解析到表格单元格");
        return result;
    }
    result.ok = true;
    return result;
}

NodeEdit TableCellEdit::replaceCell(const QString& source, const AstNode* tableNode,
                                    int row, int col, const QString& newText) {
    NodeEdit edit;
    const TableCellParseResult parsed = parse(source, tableNode);
    if (!parsed.ok) {
        edit.error = parsed.error;
        return edit;
    }
    if (newText.contains(QStringLiteral("\\begin{"))
        || newText.contains(QStringLiteral("\\end{"))) {
        edit.error = QStringLiteral("单元格不允许插入环境");
        return edit;
    }
    int braces = 0;
    for (int i = 0; i < newText.size(); ++i) {
        if (newText.at(i) == QLatin1Char('\\')) { ++i; continue; }
        if (newText.at(i) == QLatin1Char('{')) ++braces;
        else if (newText.at(i) == QLatin1Char('}')) {
            if (braces > 0) --braces; // 多余的 } 会在 escapeCellText 中自动转义
        }
    }
    if (braces != 0) {
        edit.error = QStringLiteral("单元格内容花括号不匹配");
        return edit;
    }
    for (const TableCellSpan& cell : parsed.cells) {
        if (cell.row == row && cell.col == col) {
            edit.ok = true;
            edit.pos = cell.start;
            edit.removed = cell.end - cell.start;
            edit.inserted = escapeCellText(newText);
            edit.cursorAfter = cell.start + edit.inserted.size();
            edit.label = QStringLiteral("table-cell-edit");
            edit.targetNodeId = tableNode->id;
            return edit;
        }
    }
    edit.error = QStringLiteral("单元格不存在");
    return edit;
}

} // namespace paper
