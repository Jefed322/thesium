#pragma once

#include <QDialog>

#include "BibEntry.h"

class QFormLayout;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace paper {

/**
 * 文献条目编辑对话框（EndNote "Edit Reference" 等价）。
 * 对话框不直接写库：调用方读取 entry() 后统一 save() + emit libraryChanged()。
 */
class BibEntryEditDialog : public QDialog {
    Q_OBJECT
public:
    explicit BibEntryEditDialog(const PaperStudio::Bib::BibEntry& entry,
                                QWidget* parent = nullptr);

    PaperStudio::Bib::BibEntry entry() const;

private Q_SLOTS:
    void onFieldChanged();

private:
    PaperStudio::Bib::BibEntry m_original;
    QLineEdit* m_title = nullptr;
    QLineEdit* m_authors = nullptr;
    QLineEdit* m_year = nullptr;
    QLineEdit* m_journal = nullptr;
    QLineEdit* m_volume = nullptr;
    QLineEdit* m_number = nullptr;
    QLineEdit* m_pages = nullptr;
    QLineEdit* m_doi = nullptr;
    QLineEdit* m_keywords = nullptr;
    QSpinBox* m_rating = nullptr;
    QPlainTextEdit* m_notes = nullptr;
    QPushButton* m_okButton = nullptr;
};

} // namespace paper
