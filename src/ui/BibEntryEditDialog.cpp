#include "BibEntryEditDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace paper {

BibEntryEditDialog::BibEntryEditDialog(const PaperStudio::Bib::BibEntry& entry,
                                       QWidget* parent)
    : QDialog(parent), m_original(entry) {
    setWindowTitle(QStringLiteral("编辑文献"));
    setObjectName(QStringLiteral("bibEntryEditDialog"));
    resize(560, 620);

    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(QStringLiteral("引用键：") + entry.key, this));

    auto* form = new QFormLayout;
    m_title = new QLineEdit(entry.title(), this);
    m_title->setObjectName(QStringLiteral("bibEditTitle"));
    m_authors = new QLineEdit(entry.authors().join(QStringLiteral(" and ")), this);
    m_year = new QLineEdit(entry.year(), this);
    m_journal = new QLineEdit(entry.get(QStringLiteral("journal")), this);
    m_volume = new QLineEdit(entry.get(QStringLiteral("volume")), this);
    m_number = new QLineEdit(entry.get(QStringLiteral("number")), this);
    m_pages = new QLineEdit(entry.get(QStringLiteral("pages")), this);
    m_doi = new QLineEdit(entry.get(QStringLiteral("doi")), this);
    m_keywords = new QLineEdit(entry.get(QStringLiteral("keywords")), this);
    m_rating = new QSpinBox(this);
    m_rating->setRange(0, 5);
    m_rating->setValue(entry.rating);

    form->addRow(QStringLiteral("题名"), m_title);
    form->addRow(QStringLiteral("作者"), m_authors);
    form->addRow(QStringLiteral("年份"), m_year);
    form->addRow(QStringLiteral("期刊/出处"), m_journal);
    form->addRow(QStringLiteral("卷"), m_volume);
    form->addRow(QStringLiteral("期"), m_number);
    form->addRow(QStringLiteral("页码"), m_pages);
    form->addRow(QStringLiteral("DOI"), m_doi);
    form->addRow(QStringLiteral("关键词"), m_keywords);
    form->addRow(QStringLiteral("星级"), m_rating);
    root->addLayout(form);

    root->addWidget(new QLabel(QStringLiteral("研究笔记"), this));
    m_notes = new QPlainTextEdit(entry.notes, this);
    m_notes->setObjectName(QStringLiteral("bibNotesEdit"));
    m_notes->setPlaceholderText(QStringLiteral("记录核心结论、实验方法、研究缺口等；随文献库保存"));
    m_notes->setMinimumHeight(180);
    root->addWidget(m_notes, 1);

    auto* buttons = new QDialogButtonBox(this);
    m_okButton = buttons->addButton(QStringLiteral("保存"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    m_okButton->setObjectName(QStringLiteral("bibEditSave"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(m_title, &QLineEdit::textChanged, this, &BibEntryEditDialog::onFieldChanged);
}

PaperStudio::Bib::BibEntry BibEntryEditDialog::entry() const {
    PaperStudio::Bib::BibEntry result = m_original;
    auto setField = [&result](const QString& name, const QString& value) {
        if (value.trimmed().isEmpty()) result.fields.remove(name);
        else result.fields.insert(name, value.trimmed());
    };
    setField(QStringLiteral("title"), m_title->text());
    setField(QStringLiteral("author"), m_authors->text());
    setField(QStringLiteral("year"), m_year->text());
    setField(QStringLiteral("journal"), m_journal->text());
    setField(QStringLiteral("volume"), m_volume->text());
    setField(QStringLiteral("number"), m_number->text());
    setField(QStringLiteral("pages"), m_pages->text());
    setField(QStringLiteral("doi"), m_doi->text());
    setField(QStringLiteral("keywords"), m_keywords->text());
    result.rating = m_rating->value();
    result.notes = m_notes->toPlainText();
    return result;
}

void BibEntryEditDialog::onFieldChanged() {
    if (m_okButton) m_okButton->setEnabled(!m_title->text().trimmed().isEmpty());
}

} // namespace paper
