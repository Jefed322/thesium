#pragma once

#include <QDialog>
#include <QString>

class QComboBox;
class QLineEdit;
class QSpinBox;

namespace paper {

/** TeXstudio 风格命令向导：表格 / 图片 / 公式 / 引用。 */
class CommandWizardDialog : public QDialog {
    Q_OBJECT
public:
    explicit CommandWizardDialog(QWidget* parent = nullptr);

    QString generatedLatex() const;
    void regenerate();

private Q_SLOTS:
    void onTypeChanged(int index);

private:
    QComboBox* m_type = nullptr;
    QLineEdit* m_argument = nullptr;
    QSpinBox* m_rows = nullptr;
    QSpinBox* m_cols = nullptr;
    QString m_generated;
};

} // namespace paper
