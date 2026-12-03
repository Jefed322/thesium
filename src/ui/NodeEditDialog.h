#pragma once

#include <QDialog>
#include <QString>
#include <QVector>

#include "NodeEditor.h"

class QComboBox;
class QDialogButtonBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QWidget;

namespace paper {
struct AstNode;
}

/** 可视化节点的受控编辑器：编辑文本与属性，底层翻译为源码区间替换。 */
class NodeEditDialog : public QDialog {
    Q_OBJECT

public:
    NodeEditDialog(const paper::AstNode* node, const paper::NodeCapability& cap,
                   const QString& source, QWidget* parent = nullptr);

    QVector<paper::NodeEdit> edits() const { return m_edits; }

private slots:
    void rebuildEdits();

private:
    const paper::AstNode* m_node = nullptr;
    paper::NodeCapability m_cap;
    QString m_source;
    QVector<paper::NodeEdit> m_edits;

    QPlainTextEdit* m_textEdit = nullptr;
    QPlainTextEdit* m_rawEdit = nullptr;
    QComboBox* m_levelCombo = nullptr;
    QComboBox* m_styleCombo = nullptr;
    QComboBox* m_envCombo = nullptr;
    QLineEdit* m_keysEdit = nullptr;
    QLineEdit* m_keyEdit = nullptr;
    QLineEdit* m_labelEdit = nullptr;
    QLineEdit* m_envSpecEdit = nullptr;
    QLineEdit* m_pathEdit = nullptr;
    QLineEdit* m_widthEdit = nullptr;
    QLabel* m_preview = nullptr;
    QPushButton* m_deleteCiteButton = nullptr;
    QDialogButtonBox* m_buttons = nullptr;
};
