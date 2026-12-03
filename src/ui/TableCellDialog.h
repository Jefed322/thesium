#pragma once

#include "AstNode.h"
#include "NodeEditor.h"

#include <QDialog>
#include <QVector>

class QTableWidget;

namespace paper {

/** 受控表格单元格编辑面板：仅允许简单 tabular，复杂结构给出降级提示。 */
class TableCellDialog : public QDialog {
public:
    TableCellDialog(const AstNode* tableNode, const QString& source, QWidget* parent = nullptr);

    QVector<NodeEdit> edits() const { return m_edits; }

private slots:
    void commit();

private:
    const AstNode* m_node = nullptr;
    QString m_source;
    QTableWidget* m_table = nullptr;
    QVector<NodeEdit> m_edits;
};

} // namespace paper
