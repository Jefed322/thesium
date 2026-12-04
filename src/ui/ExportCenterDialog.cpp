#include "ExportCenterDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace paper {

ExportCenterDialog::ExportCenterDialog(const QList<PaperStudio::Bib::BibEntry>& entries,
                                       QWidget* parent)
    : QDialog(parent), m_entries(entries) {
    setWindowTitle(QStringLiteral("导出文献"));
    setObjectName(QStringLiteral("bibExportCenter"));
    resize(680, 520);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout;

    m_formatCombo = new QComboBox(this);
    m_formatCombo->setObjectName(QStringLiteral("bibExportFormat"));
    using Format = PaperStudio::Bib::ReferenceExporter::Format;
    m_formatCombo->addItem(PaperStudio::Bib::ReferenceExporter::formatName(Format::Bib),
                           static_cast<int>(Format::Bib));
    m_formatCombo->addItem(PaperStudio::Bib::ReferenceExporter::formatName(Format::Ris),
                           static_cast<int>(Format::Ris));
    m_formatCombo->addItem(PaperStudio::Bib::ReferenceExporter::formatName(Format::Enw),
                           static_cast<int>(Format::Enw));
    form->addRow(QStringLiteral("格式"), m_formatCombo);

    m_pathEdit = new QLineEdit(this);
    m_pathEdit->setObjectName(QStringLiteral("bibExportPath"));
    auto* browseButton = new QPushButton(QStringLiteral("浏览…"), this);
    auto* pathRow = new QHBoxLayout;
    pathRow->addWidget(m_pathEdit, 1);
    pathRow->addWidget(browseButton);
    form->addRow(QStringLiteral("输出文件"), pathRow);
    root->addLayout(form);

    m_summary = new QLabel(QStringLiteral("共 %1 条文献").arg(m_entries.size()), this);
    root->addWidget(m_summary);

    m_preview = new QTextBrowser(this);
    m_preview->setObjectName(QStringLiteral("bibExportPreview"));
    root->addWidget(m_preview, 1);

    auto* buttons = new QDialogButtonBox(this);
    buttons->addButton(QStringLiteral("导出"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(browseButton, &QPushButton::clicked, this, &ExportCenterDialog::onBrowse);
    connect(m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ExportCenterDialog::refreshPreview);
    refreshPreview();
}

QString ExportCenterDialog::filePath() const { return m_pathEdit->text().trimmed(); }

PaperStudio::Bib::ReferenceExporter::Format ExportCenterDialog::format() const {
    return static_cast<PaperStudio::Bib::ReferenceExporter::Format>(
        m_formatCombo->currentData().toInt());
}

void ExportCenterDialog::onBrowse() {
    using Format = PaperStudio::Bib::ReferenceExporter::Format;
    const Format f = format();
    const QString filter = QStringLiteral("%1 (*.%2);;所有文件 (*.*)")
        .arg(PaperStudio::Bib::ReferenceExporter::formatName(f),
             PaperStudio::Bib::ReferenceExporter::fileSuffix(f));
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出到文件"),
                                                       QString(), filter);
    if (!path.isEmpty()) m_pathEdit->setText(path);
}

void ExportCenterDialog::refreshPreview() {
    const QList<PaperStudio::Bib::BibEntry> previewEntries = m_entries.mid(0, 5);
    const QString text = PaperStudio::Bib::ReferenceExporter::exportText(previewEntries, format());
    m_preview->setPlainText(text);
}

} // namespace paper
