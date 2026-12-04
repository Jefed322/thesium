#pragma once

#include <QDialog>

#include "ReferenceExporter.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;

namespace paper {

/** 导出中心：格式 + 范围 + 预览；对应 EndNote 的 File > Export。 */
class ExportCenterDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExportCenterDialog(const QList<PaperStudio::Bib::BibEntry>& entries,
                                QWidget* parent = nullptr);

    QString filePath() const;
    PaperStudio::Bib::ReferenceExporter::Format format() const;

private Q_SLOTS:
    void onBrowse();
    void refreshPreview();

private:
    QLineEdit* m_pathEdit = nullptr;
    QComboBox* m_formatCombo = nullptr;
    QTextBrowser* m_preview = nullptr;
    QLabel* m_summary = nullptr;
    QList<PaperStudio::Bib::BibEntry> m_entries;
};

} // namespace paper
