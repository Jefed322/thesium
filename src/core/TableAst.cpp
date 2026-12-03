#include "TableAst.h"

#include <algorithm>

namespace paper {
namespace {

QString beginTag() { return QStringLiteral("\\begin{tabular}"); }
QString endTag() { return QStringLiteral("\\end{tabular}"); }

/** 返回 open 之后与之匹配 close 的下一个位置；转义字符整体跳过。 */
int readBalanced(const QString& s, int i, QChar open, QChar close) {
    if (i < 0 || i >= s.size() || s.at(i) != open) return -1;
    int depth = 0;
    for (int p = i; p < s.size(); ++p) {
        const QChar ch = s.at(p);
        if (ch == QLatin1Char('\\')) { ++p; continue; }
        if (ch == open) ++depth;
        else if (ch == close) {
            if (--depth == 0) return p + 1;
        }
    }
    return -1;
}

/** cmdStart 指向 \\begin / \\end 的命令字母起点，返回环境名与右花括号之后的位置。 */
QString envNameAt(const QString& s, int cmdStart, int* afterOut) {
    int i = cmdStart;
    while (i < s.size() && s.at(i).isLetter()) ++i;
    while (i < s.size() && s.at(i).isSpace()) ++i;
    if (afterOut) *afterOut = i;
    if (i >= s.size() || s.at(i) != QLatin1Char('{')) return QString();
    const int j = readBalanced(s, i, QLatin1Char('{'), QLatin1Char('}'));
    if (j < 0) return QString();
    if (afterOut) *afterOut = j;
    return s.mid(i + 1, j - i - 2);
}

/** 从 \\multicolumn{2}{c}{...} / \\multirow{2}{*}{...} 中提取跨度数字。 */
int spanFromCommand(const QString& raw, const QString& cmd) {
    const int idx = raw.indexOf(cmd);
    if (idx < 0) return 0;
    int i = idx + cmd.size();
    while (i < raw.size() && raw.at(i).isSpace()) ++i;
    if (i >= raw.size() || raw.at(i) != QLatin1Char('{')) return 0;
    const int j = readBalanced(raw, i, QLatin1Char('{'), QLatin1Char('}'));
    if (j < 0) return 0;
    bool ok = false;
    const int n = raw.mid(i + 1, j - i - 2).trimmed().toInt(&ok);
    return (ok && n > 0) ? n : 0;
}

bool containsBooktabs(const QString& s) {
    return s.contains(QStringLiteral("\\toprule"))
        || s.contains(QStringLiteral("\\midrule"))
        || s.contains(QStringLiteral("\\bottomrule"))
        || s.contains(QStringLiteral("\\cmidrule"));
}

/** 判断末段是否只有横线规则与空白（不是真实单元格内容）。 */
bool isRuleOnly(const QString& s) {
    QString t = s;
    auto strip = [&t](const QString& cmd) {
        int idx = 0;
        while ((idx = t.indexOf(cmd, idx)) >= 0) {
            int end = idx + cmd.size();
            if (end < t.size() && (t.at(end) == QLatin1Char('{')
                                   || t.at(end) == QLatin1Char('['))) {
                const QChar open = t.at(end);
                const QChar close = (open == QLatin1Char('{')) ? QLatin1Char('}') : QLatin1Char(']');
                const int e = readBalanced(t, end, open, close);
                if (e > 0) end = e;
            }
            t.remove(idx, end - idx);
        }
    };
    strip(QStringLiteral("\\hline"));
    strip(QStringLiteral("\\cline"));
    strip(QStringLiteral("\\toprule"));
    strip(QStringLiteral("\\midrule"));
    strip(QStringLiteral("\\bottomrule"));
    strip(QStringLiteral("\\cmidrule"));
    strip(QStringLiteral("\\\\"));
    return t.trimmed().isEmpty();
}

/** 拆分单元格时脱去 \\multicolumn / \\multirow 外壳。 */
QString unwrapSpan(const QString& raw) {
    QString s = raw;
    for (;;) {
        bool changed = false;
        const QString cmds[2] = { QStringLiteral("\\multicolumn"), QStringLiteral("\\multirow") };
        for (const QString& cmd : cmds) {
            if (!s.startsWith(cmd)) continue;
            int i = cmd.size();
            if (i >= s.size() || s.at(i) != QLatin1Char('{')) continue;
            const int a = readBalanced(s, i, QLatin1Char('{'), QLatin1Char('}'));
            if (a < 0) continue;
            int b = a;
            while (b < s.size() && s.at(b).isSpace()) ++b;
            if (b >= s.size() || s.at(b) != QLatin1Char('{')) continue;
            const int c = readBalanced(s, b, QLatin1Char('{'), QLatin1Char('}'));
            if (c < 0) continue;
            int d = c;
            while (d < s.size() && s.at(d).isSpace()) ++d;
            if (d >= s.size() || s.at(d) != QLatin1Char('{')) continue;
            const int e = readBalanced(s, d, QLatin1Char('{'), QLatin1Char('}'));
            if (e < 0 || e != s.size()) continue;
            s = s.mid(d + 1, e - d - 2);
            changed = true;
            break;
        }
        if (!changed) break;
    }
    return s;
}

/** 返回单元格开头的横线命令（含其前后空白），这些属于版式而非单元格内容。 */
QString leadingRulesPrefix(const QString& raw) {
    int i = 0;
    const auto isRule = [](const QString& s, int p, int* endOut) {
        if (p >= s.size() || s.at(p) != QLatin1Char('\\')) return false;
        int q = p + 1;
        while (q < s.size() && s.at(q).isLetter()) ++q;
        const QString cmd = s.mid(p + 1, q - p - 1);
        if (cmd != QLatin1String("hline") && cmd != QLatin1String("cline")
            && cmd != QLatin1String("toprule") && cmd != QLatin1String("midrule")
            && cmd != QLatin1String("bottomrule") && cmd != QLatin1String("cmidrule")) {
            return false;
        }
        int end = q;
        while (end < s.size() && s.at(end).isSpace()) ++end;
        if (end < s.size() && (s.at(end) == QLatin1Char('{')
                               || s.at(end) == QLatin1Char('['))) {
            const QChar open = s.at(end);
            const QChar close = (open == QLatin1Char('{')) ? QLatin1Char('}') : QLatin1Char(']');
            const int e = readBalanced(s, end, open, close);
            if (e > 0) {
                end = e;
                while (end < s.size() && s.at(end).isSpace()) ++end;
            }
        }
        *endOut = end;
        return true;
    };

    for (;;) {
        const int wsStart = i;
        while (i < raw.size() && raw.at(i).isSpace()) ++i;
        int end = i;
        if (!isRule(raw, i, &end)) {
            i = wsStart;  // 空白不属于规则前缀，留在单元格内容里
            break;
        }
        i = end;
    }
    return raw.left(i);
}

/** 保证 rows*cols 矩形完整：越界/冲突单元格剔除，空缺补空单元格。 */
void normalize(TableGrid& g) {
    if (g.rows < 1) g.rows = 1;
    if (g.cols < 1) g.cols = 1;
    QVector<char> occupied(g.rows * g.cols, 0);
    QVector<TableCell> kept;
    for (const TableCell& c : g.cells) {
        if (c.row < 0 || c.col < 0 || c.row >= g.rows || c.col >= g.cols) continue;
        const int rs = qMax(1, c.rowSpan);
        const int cs = qMax(1, c.colSpan);
        if (c.row + rs > g.rows || c.col + cs > g.cols) continue;
        bool conflict = false;
        for (int r = c.row; r < c.row + rs && !conflict; ++r) {
            for (int q = c.col; q < c.col + cs; ++q) {
                if (occupied[r * g.cols + q]) { conflict = true; break; }
            }
        }
        if (conflict) continue;
        for (int r = c.row; r < c.row + rs; ++r) {
            for (int q = c.col; q < c.col + cs; ++q) occupied[r * g.cols + q] = 1;
        }
        kept.append(c);
    }
    for (int r = 0; r < g.rows; ++r) {
        for (int q = 0; q < g.cols; ++q) {
            if (occupied[r * g.cols + q]) continue;
            TableCell empty;
            empty.row = r;
            empty.col = q;
            kept.append(empty);
        }
    }
    std::sort(kept.begin(), kept.end(), [](const TableCell& a, const TableCell& b) {
        if (a.row != b.row) return a.row < b.row;
        return a.col < b.col;
    });
    g.cells = kept;
    g.hasMultiSpan = false;
    for (const TableCell& c : g.cells) {
        if (c.colSpan > 1 || c.rowSpan > 1) { g.hasMultiSpan = true; break; }
    }
}

TableCell* cellAt(TableGrid& g, int row, int col) {
    for (TableCell& c : g.cells) {
        if (c.row == row && c.col == col) return &c;
    }
    return nullptr;
}

} // namespace

TableGrid TableAst::parse(const QString& source, int start, int end) {
    if (start < 0) start = 0;
    if (end > source.size()) end = source.size();

    auto fail = [&]() -> TableGrid {
        TableGrid bad;
        bad.hasUnsupported = true;
        bad.tableStart = start;
        bad.tableEnd = end;
        bad.raw = source.mid(start, qMax(0, end - start));
        return bad;
    };

    if (end <= start) return fail();

    const QString bt = beginTag();
    const int b = source.indexOf(bt, start);
    if (b < 0 || b >= end) return fail();

    int i = b + bt.size();
    while (i < end && source.at(i).isSpace()) ++i;
    if (i < end && source.at(i) == QLatin1Char('[')) {
        const int j = readBalanced(source, i, QLatin1Char('['), QLatin1Char(']'));
        if (j < 0 || j > end) return fail();
        i = j;
    }
    while (i < end && source.at(i).isSpace()) ++i;
    if (i >= end || source.at(i) != QLatin1Char('{')) return fail();
    const int specEnd = readBalanced(source, i, QLatin1Char('{'), QLatin1Char('}'));
    if (specEnd < 0 || specEnd > end) return fail();

    TableGrid g;
    g.colSpec = source.mid(i, specEnd - i);
    i = specEnd;

    // 用环境栈寻找同一层的 \\end{tabular}，跳过任何嵌套环境。
    int bodyEnd = -1;
    int endTagEnd = -1;
    int depth = 0;
    for (int p = i; p < end; ++p) {
        if (source.at(p) != QLatin1Char('\\')) continue;
        int q = p + 1;
        while (q < end && source.at(q).isLetter()) ++q;
        const QString cmd = source.mid(p + 1, q - p - 1);
        if (cmd == QLatin1String("begin") || cmd == QLatin1String("end")) {
            int after = q;
            const QString name = envNameAt(source, p + 1, &after);
            if (cmd == QLatin1String("begin")) {
                ++depth;
            } else if (depth == 0) {
                if (name == QLatin1String("tabular")) {
                    bodyEnd = p;
                    endTagEnd = after;
                    break;
                }
            } else {
                --depth;
            }
            p = after - 1;
        } else {
            p = q - 1;
        }
    }
    if (bodyEnd < 0 || endTagEnd < 0) return fail();

    const int contentStart = i;
    int cellStart = i;
    int lastCellEnd = i;
    int braceDepth = 0;
    int envDepth = 0;
    int row = 0;
    int col = 0;
    bool haveCell = false;
    QVector<TableCell> cells;
    const QString multiCol = QStringLiteral("\\multicolumn");
    const QString multiRow = QStringLiteral("\\multirow");

    auto commitCell = [&](int p) -> TableCell {
        TableCell c;
        c.row = row;
        c.col = col;
        const QString full = source.mid(cellStart, p - cellStart);
        const QString rules = leadingRulesPrefix(full);
        c.sourceRange[0] = cellStart + rules.size();
        c.sourceRange[1] = p;
        c.raw = full.mid(rules.size());
        c.leading = (haveCell ? source.mid(lastCellEnd, cellStart - lastCellEnd) : QString())
                    + rules;
        const int cs = spanFromCommand(c.raw, multiCol);
        const int rs = spanFromCommand(c.raw, multiRow);
        if (cs > 0) c.colSpan = cs;
        if (rs > 0) c.rowSpan = rs;
        if (c.colSpan > 1 || c.rowSpan > 1) g.hasMultiSpan = true;
        if (c.raw.contains(QStringLiteral("\\begin{"))
            || c.raw.contains(QStringLiteral("\\end{"))) {
            c.nested = true;
            g.hasUnsupported = true;
        }
        cells.append(c);
        haveCell = true;
        lastCellEnd = p;
        return c;
    };

    for (int p = contentStart; p < bodyEnd;) {
        const QChar ch = source.at(p);
        if (ch == QLatin1Char('\\')) {
            if (p + 1 >= bodyEnd) { ++p; continue; }
            const QChar nx = source.at(p + 1);
            if (nx == QLatin1Char('\\') && braceDepth == 0 && envDepth == 0) {
                commitCell(p);
                ++row;
                col = 0;
                p += 2;
                // 行首空格属于版式（leading）；换行保留在单元格内容中，
                // 以维持 raw 的逐字节往返语义。
                while (p < bodyEnd && (source.at(p) == QLatin1Char(' ')
                                       || source.at(p) == QLatin1Char('\t'))) ++p;
                cellStart = p;
                continue;
            }
            if (nx == QLatin1Char('&') || nx == QLatin1Char('{')
                || nx == QLatin1Char('}') || nx == QLatin1Char('\\')) {
                p += 2;
                continue;
            }
            int q = p + 1;
            while (q < bodyEnd && source.at(q).isLetter()) ++q;
            const QString cmd = source.mid(p + 1, q - p - 1);
            if (cmd == QLatin1String("begin") || cmd == QLatin1String("end")) {
                int after = q;
                envNameAt(source, p + 1, &after);
                if (cmd == QLatin1String("begin")) ++envDepth;
                else envDepth = qMax(0, envDepth - 1);
                p = qMax(q, after);
                continue;
            }
            p = q;
            continue;
        }
        if (ch == QLatin1Char('{')) { ++braceDepth; ++p; continue; }
        if (ch == QLatin1Char('}')) {
            braceDepth = qMax(0, braceDepth - 1);
            ++p;
            continue;
        }
        if (braceDepth == 0 && envDepth == 0 && ch == QLatin1Char('&')) {
            const TableCell done = commitCell(p);
            // 跨列单元格占据多个位置，下一单元格从跨度之后开始。
            col += qMax(1, done.colSpan);
            ++p;
            cellStart = p;
            continue;
        }
        ++p;
    }
    const int beforeFinalEnd = lastCellEnd;
    const int finalCellStart = cellStart;
    commitCell(bodyEnd);
    // 行分隔符后只剩横线规则时，不应产生幽灵单元格；把这段留给 epilogue。
    if (!cells.isEmpty() && isRuleOnly(cells.last().raw)) {
        cells.removeLast();
        lastCellEnd = beforeFinalEnd;
        if (finalCellStart - beforeFinalEnd >= 2
            && source.mid(beforeFinalEnd, 2) == QStringLiteral("\\\\")) {
            row = qMax(0, row - 1);
        }
    }

    g.tableStart = b;
    g.tableEnd = endTagEnd;
    g.raw = source.mid(b, endTagEnd - b);
    g.prelude = source.mid(b, contentStart - b);
    g.epilogue = source.mid(lastCellEnd, endTagEnd - lastCellEnd);
    g.cells = cells;
    g.rows = row + 1;
    g.cols = 1;
    for (const TableCell& c : g.cells) g.cols = qMax(g.cols, c.col + c.colSpan);
    g.hasBooktabs = containsBooktabs(g.prelude) || containsBooktabs(g.epilogue);
    for (const TableCell& c : g.cells) {
        if (containsBooktabs(c.leading)) { g.hasBooktabs = true; break; }
    }
    return g;
}

QString TableAst::toLatex(const TableGrid& grid) {
    if (grid.hasUnsupported && grid.cells.isEmpty()) return grid.raw;

    if (!grid.layoutDirty && !grid.raw.isEmpty()) {
        QString out = grid.prelude;
        out.reserve(grid.raw.size() + 16);
        for (const TableCell& c : grid.cells) {
            out += c.leading;
            out += c.raw;
        }
        out += grid.epilogue;
        return out;
    }

    // 结构被修改：重建规范骨架，但逐字节保留每个未修改单元格的 raw。
    QString out = beginTag() + grid.colSpec;
    if (grid.hasBooktabs) out += QStringLiteral("\n\\toprule");
    for (int r = 0; r < grid.rows; ++r) {
        QVector<const TableCell*> rowCells;
        for (const TableCell& c : grid.cells) {
            if (c.row == r) rowCells.append(&c);
        }
        std::sort(rowCells.begin(), rowCells.end(),
                  [](const TableCell* a, const TableCell* b) { return a->col < b->col; });
        out += QLatin1Char('\n');
        for (int k = 0; k < rowCells.size(); ++k) {
            if (k > 0) out += QStringLiteral(" & ");
            out += rowCells.at(k)->raw;
        }
        if (grid.hasBooktabs && r == 0) out += QStringLiteral("\n\\midrule");
        if (r + 1 < grid.rows) out += QStringLiteral(" \\\\\n");
    }
    if (grid.hasBooktabs) out += QStringLiteral("\n\\bottomrule");
    out += QStringLiteral("\n") + endTag();
    return out;
}

TableGrid TableAst::replaceCell(const TableGrid& grid, int row, int col,
                                const QString& newText) {
    TableGrid out = grid;
    if (TableCell* c = cellAt(out, row, col)) c->raw = newText;
    return out;
}

TableGrid TableAst::mergeCells(const TableGrid& grid, int row, int col,
                               int rowSpan, int colSpan) {
    TableGrid out = grid;
    if (out.rows < 1 || out.cols < 1) return out;
    const int r0 = qBound(0, row, out.rows - 1);
    const int c0 = qBound(0, col, out.cols - 1);
    const int rs = qBound(1, rowSpan, out.rows - r0);
    const int cs = qBound(1, colSpan, out.cols - c0);

    QVector<int> covered;
    for (int k = 0; k < out.cells.size(); ++k) {
        const TableCell& c = out.cells.at(k);
        if (c.row >= r0 && c.row < r0 + rs && c.col >= c0 && c.col < c0 + cs) {
            covered.append(k);
        }
    }
    if (covered.isEmpty()) return out;

    int anchor = covered.first();
    for (int k : covered) {
        if (out.cells.at(k).row == r0 && out.cells.at(k).col == c0) { anchor = k; break; }
    }
    TableCell merged = out.cells.at(anchor);
    QString body = unwrapSpan(merged.raw);
    if (cs > 1) {
        body = QStringLiteral("\\multicolumn{") + QString::number(cs)
             + QStringLiteral("}{c}{") + body + QLatin1Char('}');
    }
    if (rs > 1) {
        body = QStringLiteral("\\multirow{") + QString::number(rs)
             + QStringLiteral("}{*}{") + body + QLatin1Char('}');
    }
    merged.row = r0;
    merged.col = c0;
    merged.rowSpan = rs;
    merged.colSpan = cs;
    merged.raw = body;
    merged.nested = false;
    merged.leading = out.cells.at(anchor).leading;

    for (int k = covered.size() - 1; k >= 0; --k) out.cells.removeAt(covered.at(k));
    out.cells.append(merged);
    out.hasMultiSpan = true;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid TableAst::splitCells(const TableGrid& grid, int row, int col) {
    TableGrid out = grid;
    TableCell* c = cellAt(out, row, col);
    if (!c || (c->rowSpan <= 1 && c->colSpan <= 1)) return out;
    c->raw = unwrapSpan(c->raw);
    c->rowSpan = 1;
    c->colSpan = 1;
    c->nested = false;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid TableAst::addRow(const TableGrid& grid, int atRow) {
    TableGrid out = grid;
    const int at = atRow < 0 ? out.rows : qBound(0, atRow, out.rows);
    for (TableCell& c : out.cells) {
        if (c.row >= at) ++c.row;
    }
    ++out.rows;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid TableAst::addColumn(const TableGrid& grid, int atCol) {
    TableGrid out = grid;
    const int at = atCol < 0 ? out.cols : qBound(0, atCol, out.cols);
    for (TableCell& c : out.cells) {
        if (c.col >= at) ++c.col;
    }
    ++out.cols;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid TableAst::removeRow(const TableGrid& grid, int row) {
    TableGrid out = grid;
    if (out.rows <= 1) return out;
    const int r = qBound(0, row, out.rows - 1);
    QVector<TableCell> kept;
    for (const TableCell& c : out.cells) {
        if (c.row == r) continue;
        TableCell moved = c;
        if (moved.row > r) --moved.row;
        kept.append(moved);
    }
    out.cells = kept;
    --out.rows;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid TableAst::removeColumn(const TableGrid& grid, int col) {
    TableGrid out = grid;
    if (out.cols <= 1) return out;
    const int c = qBound(0, col, out.cols - 1);
    QVector<TableCell> kept;
    for (const TableCell& cell : out.cells) {
        if (cell.col == c) continue;
        TableCell moved = cell;
        if (moved.col > c) --moved.col;
        kept.append(moved);
    }
    out.cells = kept;
    --out.cols;
    out.layoutDirty = true;
    normalize(out);
    return out;
}

TableGrid parse(const QString& source, int start, int end) {
    return TableAst::parse(source, start, end);
}

QString toLatex(const TableGrid& grid) {
    return TableAst::toLatex(grid);
}

TableGrid replaceCell(const TableGrid& grid, int row, int col, const QString& newText) {
    return TableAst::replaceCell(grid, row, col, newText);
}

TableGrid mergeCells(const TableGrid& grid, int row, int col, int rowSpan, int colSpan) {
    return TableAst::mergeCells(grid, row, col, rowSpan, colSpan);
}

TableGrid splitCells(const TableGrid& grid, int row, int col) {
    return TableAst::splitCells(grid, row, col);
}

TableGrid addRow(const TableGrid& grid, int atRow) {
    return TableAst::addRow(grid, atRow);
}

TableGrid addColumn(const TableGrid& grid, int atCol) {
    return TableAst::addColumn(grid, atCol);
}

TableGrid removeRow(const TableGrid& grid, int row) {
    return TableAst::removeRow(grid, row);
}

TableGrid removeColumn(const TableGrid& grid, int col) {
    return TableAst::removeColumn(grid, col);
}

} // namespace paper
