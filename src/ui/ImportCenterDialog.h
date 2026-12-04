#pragma once

#include <QDialog>

#include "ImportFilter.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace paper {

/** 导入中心：选择过滤器 + 文件 + 预览提示，对应 EndNote 的 Import Filter 流程。 */
class ImportCenterDialog : public QDialog {
    Q_OBJECT
public:
    explicit ImportCenterDialog(QWidget* parent = nullptr);

    QString filePath() const;
    QString filterId() const;

private Q_SLOTS:
    void onBrowse();
    void onFilterChanged();

private:
    QLineEdit* m_pathEdit = nullptr;
    QComboBox* m_filterCombo = nullptr;
    QLabel* m_noteLabel = nullptr;
    QPushButton* m_okButton = nullptr;
};

} // namespace paper
