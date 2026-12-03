#include "CrossRefDialog.h"

#include <QDialogButtonBox>
#include <QListWidget>
#include <QVBoxLayout>

namespace paper {

CrossRefDialog::CrossRefDialog(const QStringList& keys, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("插入交叉引用"));
    auto* root = new QVBoxLayout(this);
    m_list = new QListWidget(this);
    m_list->addItems(keys);
    root->addWidget(m_list);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         Qt::Horizontal, this);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (!keys.isEmpty()) m_list->setCurrentRow(0);
}

QString CrossRefDialog::selectedKey() const {
    return m_list && m_list->currentItem() ? m_list->currentItem()->text() : QString();
}

} // namespace paper
