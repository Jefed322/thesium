#include "TableCellDialog.h"

#include "TableCellEdit.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace paper {

TableCellDialog::TableCellDialog(const AstNode* tableNode, const QString& source,
                                 QWidget* parent)
    : QDialog(parent), m_node(tableNode), m_source(source) {
    setWindowTitle(QStringLiteral("编辑表格单元格"));
    resize(680, 360);
    auto* root = new QVBoxLayout(this);
    const TableCellParseResult parsed = TableCellEdit::parse(source, tableNode);

    auto* hint = new QLabel(parsed.ok
        ? QStringLiteral("双击单元格修改文字；&、} 会自动转义。合并单元格请改用源码视图。")
        : parsed.error, this);
    hint->setWordWrap(true);
    root->addWidget(hint);

    m_table = new QTableWidget(this);
    if (parsed.ok) {
        int rows = 0;
        int cols = 0;
        for (const TableCellSpan& cell : parsed.cells) {
            rows = qMax(rows, cell.row + 1);
            cols = qMax(cols, cell.col + 1);
        }
        m_table->setRowCount(rows);
        m_table->setColumnCount(cols);
        m_table->setHorizontalHeaderLabels([cols]() {
            QStringList labels;
            for (int c = 0; c < cols; ++c) labels << QStringLiteral("列 %1").arg(c + 1);
            return labels;
        }());
        for (const TableCellSpan& cell : parsed.cells) {
            auto* item = new QTableWidgetItem(cell.text.trimmed());
            item->setData(Qt::UserRole, cell.start);
            m_table->setItem(cell.row, cell.col, item);
        }
        m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    } else {
        m_table->setRowCount(0);
        m_table->setColumnCount(0);
    }
    root->addWidget(m_table);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(parsed.ok);
    connect(buttons, &QDialogButtonBox::accepted, this, &TableCellDialog::commit);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void TableCellDialog::commit() {
    m_edits.clear();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        for (int col = 0; col < m_table->columnCount(); ++col) {
            QTableWidgetItem* item = m_table->item(row, col);
            if (!item) continue;
            const int originalStart = item->data(Qt::UserRole).toInt();
            const TableCellParseResult parsed = TableCellEdit::parse(m_source, m_node);
            bool unchanged = false;
            for (const TableCellSpan& span : parsed.cells) {
                if (span.row == row && span.col == col) {
                    unchanged = (span.text.trimmed() == item->text().trimmed());
                    break;
                }
            }
            if (unchanged) continue;
            const NodeEdit edit = TableCellEdit::replaceCell(m_source, m_node, row, col,
                                                             item->text().trimmed());
            if (!edit.ok) {
                m_edits.clear();
                accept();
                return;
            }
            m_edits.append(edit);
            Q_UNUSED(originalStart);
        }
    }
    accept();
}

} // namespace paper
