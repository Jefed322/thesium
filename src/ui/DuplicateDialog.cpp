#include "DuplicateDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace paper {

DuplicateDialog::DuplicateDialog(const QList<PaperStudio::Bib::BibEntry>& entries,
                                 QWidget* parent)
    : QDialog(parent), m_entries(entries) {
    setWindowTitle(QStringLiteral("查找重复文献"));
    setObjectName(QStringLiteral("bibDuplicateDialog"));
    resize(760, 540);

    m_pairs = PaperStudio::Bib::findDuplicates(entries);

    auto* root = new QVBoxLayout(this);
    m_summary = new QLabel(this);
    m_summary->setText(QStringLiteral("发现 %1 组重复文献").arg(m_pairs.size()));
    root->addWidget(m_summary);

    m_pairList = new QListWidget(this);
    m_pairList->setObjectName(QStringLiteral("bibDuplicateList"));
    for (const auto& pair : m_pairs) {
        const QString reason = pair.reason == QStringLiteral("fingerprint")
            ? QStringLiteral("DOI 相同") : QStringLiteral("标题相似");
        m_pairList->addItem(QStringLiteral("%1  ⇄  %2  [%3, %4]")
                                .arg(pair.keyA, pair.keyB, reason)
                                .arg(pair.score, 0, 'f', 2));
    }
    root->addWidget(m_pairList, 1);

    m_preview = new QTextBrowser(this);
    m_preview->setObjectName(QStringLiteral("bibDuplicatePreview"));
    m_preview->setMinimumHeight(180);
    root->addWidget(m_preview);

    auto* actionRow = new QHBoxLayout;
    auto* mergeButton = new QPushButton(QStringLiteral("合并到首选"), this);
    mergeButton->setObjectName(QStringLiteral("bibDuplicateMerge"));
    auto* trashButton = new QPushButton(QStringLiteral("移入回收站"), this);
    trashButton->setObjectName(QStringLiteral("bibDuplicateTrash"));
    actionRow->addWidget(mergeButton);
    actionRow->addWidget(trashButton);
    actionRow->addStretch(1);
    root->addLayout(actionRow);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    root->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_pairList, &QListWidget::currentRowChanged, this, &DuplicateDialog::onPairSelected);
    connect(mergeButton, &QPushButton::clicked, this, &DuplicateDialog::onMerge);
    connect(trashButton, &QPushButton::clicked, this, &DuplicateDialog::onTrash);

    if (!m_pairs.isEmpty()) m_pairList->setCurrentRow(0);
    else refreshPreview();
}

QList<DuplicateResolution> DuplicateDialog::resolutions() const { return m_resolutions; }

void DuplicateDialog::onPairSelected(int row) {
    Q_UNUSED(row)
    refreshPreview();
}

void DuplicateDialog::refreshPreview() {
    const int row = m_pairList->currentRow();
    if (row < 0 || row >= m_pairs.size()) {
        m_preview->setText(QStringLiteral("未发现重复条目。"));
        return;
    }
    const auto& pair = m_pairs.at(row);
    const PaperStudio::Bib::BibEntry* a = nullptr;
    const PaperStudio::Bib::BibEntry* b = nullptr;
    for (const auto& e : m_entries) {
        if (e.key == pair.keyA) a = &e;
        if (e.key == pair.keyB) b = &e;
    }
    QString html = QStringLiteral("<div style='font:11pt \"Microsoft YaHei\";'>");
    html += QStringLiteral("<p><b>条目 A（首选）：</b>%1</p>").arg(a ? a->display().toHtmlEscaped() : pair.keyA);
    html += QStringLiteral("<p><b>条目 B：</b>%1</p>").arg(b ? b->display().toHtmlEscaped() : pair.keyB);
    html += QStringLiteral("<p style='color:#64748B;'>相似度 %1 · %2</p>")
                .arg(QString::number(pair.score, 'f', 2), pair.reason.toHtmlEscaped());
    html += QStringLiteral("</div>");
    m_preview->setHtml(html);
}

void DuplicateDialog::onMerge() {
    const int row = m_pairList->currentRow();
    if (row < 0 || row >= m_pairs.size()) return;
    DuplicateResolution r;
    r.action = DuplicateResolution::Merge;
    r.preferredKey = m_pairs.at(row).keyA;
    r.duplicateKey = m_pairs.at(row).keyB;
    m_resolutions << r;
    m_summary->setText(QStringLiteral("已标记 %1 组处理，共 %2 组").arg(m_resolutions.size()).arg(m_pairs.size()));
}

void DuplicateDialog::onTrash() {
    const int row = m_pairList->currentRow();
    if (row < 0 || row >= m_pairs.size()) return;
    DuplicateResolution r;
    r.action = DuplicateResolution::TrashSecond;
    r.preferredKey = m_pairs.at(row).keyA;
    r.duplicateKey = m_pairs.at(row).keyB;
    m_resolutions << r;
    m_summary->setText(QStringLiteral("已标记 %1 组处理，共 %2 组").arg(m_resolutions.size()).arg(m_pairs.size()));
}

} // namespace paper
