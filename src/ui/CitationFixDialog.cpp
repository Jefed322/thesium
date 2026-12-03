#include "CitationFixDialog.h"

#include "LocalLibrary.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace paper {

namespace {

double keySimilarity(const QString& a, const QString& b) {
    const QString x = a.toLower();
    const QString y = b.toLower();
    int common = 0;
    while (common < qMin(x.size(), y.size()) && x.at(common) == y.at(common)) ++common;
    double score = double(common) / qMax(1, qMax(x.size(), y.size()));
    if (x.contains(y) || y.contains(x)) score += 0.4;
    return score;
}

QString lineLabel(const QList<int>& lines) {
    QStringList parts;
    for (int line : lines) parts << QString::number(line);
    return parts.join(QStringLiteral(","));
}

} // namespace

CitationFixDialog::CitationFixDialog(const PaperStudio::Bib::HealthReport& report,
                                     PaperStudio::Bib::LocalLibrary* library,
                                     QWidget* parent)
    : QDialog(parent), m_library(library) {
    setWindowTitle(QStringLiteral("一键修复引用断链"));
    resize(760, 520);

    m_missingKeys = report.missing.keys();

    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(
        QStringLiteral("检出 %1 个断链 key（%2 处引用）。选择本地库条目替换，或移除该 key。")
            .arg(m_missingKeys.size())
            .arg(report.missing.size() ? [&report]() {
                     int total = 0;
                     for (const QList<int>& lines : report.missing) total += lines.size();
                     return total;
                 }()
                                       : 0), this));

    auto* columns = new QHBoxLayout;

    auto* left = new QVBoxLayout;
    left->addWidget(new QLabel(QStringLiteral("断链 key"), this));
    m_missingList = new QListWidget(this);
    for (const QString& key : m_missingKeys) {
        QListWidgetItem* item = new QListWidgetItem(
            QStringLiteral("%1（第 %2 行）").arg(key, lineLabel(report.missing.value(key))));
        item->setData(Qt::UserRole, key);
        m_missingList->addItem(item);
    }
    left->addWidget(m_missingList, 1);
    columns->addLayout(left, 1);

    auto* right = new QVBoxLayout;
    right->addWidget(new QLabel(QStringLiteral("本地库候选"), this));
    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(QStringLiteral("按题名 / 作者 / key 过滤"));
    right->addWidget(m_filterEdit);
    m_candidateList = new QListWidget(this);
    right->addWidget(m_candidateList, 1);
    columns->addLayout(right, 2);
    root->addLayout(columns, 1);

    auto* actions = new QHBoxLayout;
    m_replaceButton = new QPushButton(QStringLiteral("替换为选中条目"), this);
    m_removeButton = new QPushButton(QStringLiteral("移除该 key"), this);
    auto* autoButton = new QPushButton(QStringLiteral("自动匹配相似 key"), this);
    actions->addWidget(m_replaceButton);
    actions->addWidget(m_removeButton);
    actions->addWidget(autoButton);
    actions->addStretch(1);
    root->addLayout(actions);

    root->addWidget(new QLabel(QStringLiteral("修复预览"), this));
    m_previewLabel = new QLabel(this);
    m_previewLabel->setWordWrap(true);
    m_previewLabel->setMinimumHeight(70);
    root->addWidget(m_previewLabel);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(m_buttonBox);

    connect(m_missingList, &QListWidget::currentRowChanged,
            this, &CitationFixDialog::onMissingSelected);
    connect(m_filterEdit, &QLineEdit::textChanged,
            this, &CitationFixDialog::onFilterChanged);
    connect(m_replaceButton, &QPushButton::clicked, this, &CitationFixDialog::onReplace);
    connect(m_removeButton, &QPushButton::clicked, this, &CitationFixDialog::onRemove);
    connect(autoButton, &QPushButton::clicked, this, &CitationFixDialog::onAutoMatch);
    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    if (m_missingList->count() > 0) m_missingList->setCurrentRow(0);
    refreshCandidates();
    refreshPreview();
}

QList<CitationFixDialog::Fix> CitationFixDialog::fixes() const {
    QList<Fix> out;
    for (auto it = m_replacements.constBegin(); it != m_replacements.constEnd(); ++it) {
        out << Fix{it.key(), it.value(), false};
    }
    for (const QString& key : m_removals) {
        if (!m_replacements.contains(key)) out << Fix{key, QString(), true};
    }
    return out;
}

void CitationFixDialog::refreshCandidates() {
    m_candidateList->clear();
    if (!m_library) return;
    for (const PaperStudio::Bib::BibEntry& entry : m_library->search(m_filterEdit->text(), 100)) {
        QListWidgetItem* item = new QListWidgetItem(
            QStringLiteral("[%1] %2 — %3 (%4)")
                .arg(entry.key, entry.title(), entry.authors().join(QStringLiteral(", ")),
                     entry.year()));
        item->setData(Qt::UserRole, entry.key);
        m_candidateList->addItem(item);
    }
    if (m_candidateList->count() > 0) m_candidateList->setCurrentRow(0);
}

void CitationFixDialog::onMissingSelected() {
    const bool enabled = m_missingList->currentItem() != nullptr;
    m_replaceButton->setEnabled(enabled);
    m_removeButton->setEnabled(enabled);
}

void CitationFixDialog::onFilterChanged(const QString&) {
    refreshCandidates();
}

void CitationFixDialog::onReplace() {
    QListWidgetItem* missing = m_missingList->currentItem();
    QListWidgetItem* candidate = m_candidateList->currentItem();
    if (!missing || !candidate) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("请先选择断链 key 与本地库条目"));
        return;
    }
    const QString from = missing->data(Qt::UserRole).toString();
    const QString to = candidate->data(Qt::UserRole).toString();
    if (from == to) {
        QMessageBox::information(this, QStringLiteral("提示"),
                                 QStringLiteral("key 相同，无需替换"));
        return;
    }
    m_replacements.insert(from, to);
    m_removals.remove(from);
    refreshPreview();
}

void CitationFixDialog::onRemove() {
    QListWidgetItem* missing = m_missingList->currentItem();
    if (!missing) return;
    const QString key = missing->data(Qt::UserRole).toString();
    m_replacements.remove(key);
    m_removals.insert(key);
    refreshPreview();
}

void CitationFixDialog::onAutoMatch() {
    if (!m_library) return;
    const QList<PaperStudio::Bib::BibEntry> entries = m_library->all();
    int matched = 0;
    for (const QString& key : m_missingKeys) {
        double best = 0.0;
        QString bestKey;
        for (const PaperStudio::Bib::BibEntry& entry : entries) {
            const double score = keySimilarity(key, entry.key);
            if (score > best) {
                best = score;
                bestKey = entry.key;
            }
        }
        if (best >= 0.6 && !bestKey.isEmpty()) {
            m_replacements.insert(key, bestKey);
            m_removals.remove(key);
            ++matched;
        }
    }
    refreshPreview();
    QMessageBox::information(this, QStringLiteral("自动匹配"),
                             QStringLiteral("已为 %1 / %2 个 key 找到相似候选，请核对预览后确认。")
                                 .arg(matched).arg(m_missingKeys.size()));
}

void CitationFixDialog::refreshPreview() {
    QStringList lines;
    for (const QString& key : m_missingKeys) {
        if (m_replacements.contains(key)) {
            lines << QStringLiteral("%1 → %2").arg(key, m_replacements.value(key));
        } else if (m_removals.contains(key)) {
            lines << QStringLiteral("%1 → 移除").arg(key);
        } else {
            lines << QStringLiteral("%1 → 待处理").arg(key);
        }
    }
    m_previewLabel->setText(lines.join(QStringLiteral("　|　")));
    m_buttonBox->button(QDialogButtonBox::Ok)->setEnabled(
        !m_replacements.isEmpty() || !m_removals.isEmpty());
}

QString applyCitationFixes(const QString& source,
                           const QList<CitationFixDialog::Fix>& fixes) {
    if (fixes.isEmpty()) return source;
    QMap<QString, QString> replacements;
    QSet<QString> removals;
    for (const CitationFixDialog::Fix& fix : fixes) {
        if (fix.remove) removals.insert(fix.from);
        else replacements.insert(fix.from, fix.to);
    }

    QString result = source;
    const QList<PaperStudio::Bib::CiteOccurrence> occurrences =
        PaperStudio::Bib::CitationService::scanCitations(result);
    for (int i = occurrences.size() - 1; i >= 0; --i) {
        const PaperStudio::Bib::CiteOccurrence& occ = occurrences.at(i);
        QStringList keys;
        for (const QString& key : occ.keys) {
            if (removals.contains(key)) continue;
            const QString target = replacements.value(key, key);
            if (!target.isEmpty() && !keys.contains(target)) keys << target;
        }
        const QString replacement = keys.isEmpty()
                                        ? QString()
                                        : QStringLiteral("\\") + occ.command
                                              + QChar('{') + keys.join(QChar(',')) + QChar('}');
        result.replace(occ.start, occ.end - occ.start, replacement);
    }
    return result;
}

} // namespace paper
