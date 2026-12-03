#pragma once

#include <QDialog>
#include <QString>

#include "MathAst.h"

class QDialogButtonBox;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QVBoxLayout;
class QWidget;

namespace paper {

/**
 * 公式双视图编辑器：左侧 QTreeWidget 结构化节点，右侧 LaTeX 原始文本。
 * 结构化按钮与原始文本双向同步；accept 后返回规范化 LaTeX。
 */
class FormulaEditorDialog : public QDialog {
    Q_OBJECT

public:
    explicit FormulaEditorDialog(const QString& latex, QWidget* parent = nullptr);

    static QString edit(const QString& latex, QWidget* parent = nullptr);
    QString latex() const { return m_latex; }

protected:
    void accept() override;

private slots:
    void onRawTextChanged();
    void insertFraction();
    void insertSqrt();
    void insertSubscript();
    void insertSuperscript();
    void insertMatrix();
    void insertFence();

private:
    void rebuildTree();
    void insertStructure(MathNodeType type);
    QVector<int> selectedPath() const;

    QString m_latex;
    QPlainTextEdit* m_raw = nullptr;
    QTreeWidget* m_tree = nullptr;
    QDialogButtonBox* m_buttons = nullptr;
    bool m_syncing = false;
};

} // namespace paper
