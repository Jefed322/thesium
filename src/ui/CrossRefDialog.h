#pragma once

#include <QDialog>
#include <QStringList>

class QListWidget;

namespace paper {

/** 从文档中的 label / figure / table key 选择交叉引用目标。 */
class CrossRefDialog : public QDialog {
    Q_OBJECT

public:
    explicit CrossRefDialog(const QStringList& keys, QWidget* parent = nullptr);

    QString selectedKey() const;

private:
    QListWidget* m_list = nullptr;
};

} // namespace paper
