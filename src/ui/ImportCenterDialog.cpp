#include "ImportCenterDialog.h"

#include "ImportFilter.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace paper {

ImportCenterDialog::ImportCenterDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("导入文献"));
    setObjectName(QStringLiteral("bibImportCenter"));
    resize(560, 220);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout;

    m_pathEdit = new QLineEdit(this);
    m_pathEdit->setObjectName(QStringLiteral("bibImportPath"));
    m_pathEdit->setPlaceholderText(QStringLiteral("选择 PubMed .nbib / WoS .ciw / EndNote .enw / RIS .ris / BibTeX .bib"));
    auto* browseButton = new QPushButton(QStringLiteral("浏览…"), this);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(m_pathEdit, 1);
    pathRow->addWidget(browseButton);
    form->addRow(QStringLiteral("文件"), pathRow);

    m_filterCombo = new QComboBox(this);
    m_filterCombo->setObjectName(QStringLiteral("bibImportFilter"));
    auto& registry = PaperStudio::Bib::ImportFilterRegistry::instance();
    const auto filters = registry.filters();
    for (const auto& f : filters) {
        m_filterCombo->addItem(f.name, f.id);
    }
    form->addRow(QStringLiteral("过滤器"), m_filterCombo);

    m_noteLabel = new QLabel(this);
    m_noteLabel->setWordWrap(true);
    form->addRow(QStringLiteral("说明"), m_noteLabel);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(this);
    m_okButton = buttons->addButton(QStringLiteral("导入"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(browseButton, &QPushButton::clicked, this, &ImportCenterDialog::onBrowse);
    connect(m_filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ImportCenterDialog::onFilterChanged);
    onFilterChanged();
}

QString ImportCenterDialog::filePath() const { return m_pathEdit->text().trimmed(); }
QString ImportCenterDialog::filterId() const { return m_filterCombo->currentData().toString(); }

void ImportCenterDialog::onBrowse() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择题录文件"), QString(),
        QStringLiteral("题录文件 (*.bib *.enw *.ris *.nbib *.ciw *.txt);;所有文件 (*.*)"));
    if (!path.isEmpty()) m_pathEdit->setText(path);
}

void ImportCenterDialog::onFilterChanged() {
    const auto& registry = PaperStudio::Bib::ImportFilterRegistry::instance();
    const PaperStudio::Bib::ImportFilter f = registry.find(filterId());
    m_noteLabel->setText(f.note);
    if (m_okButton) m_okButton->setEnabled(!filePath().isEmpty());
}

} // namespace paper
