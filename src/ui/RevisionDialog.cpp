#include "RevisionDialog.h"

#include "TextDiff.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace paper {

RevisionDialog::RevisionDialog(const QString& before, const QString& after, QWidget* parent)
    : QDialog(parent), m_before(before), m_hunks(RevisionModel::build(before, after)) {
    setWindowTitle(QStringLiteral("文档比较"));
    resize(1000, 640);
    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(QStringLiteral(
        "逐块选择「接受」或「拒绝」；接受后生成完整 LaTeX 源码（不含修订标记），可单步撤销。"), this));

    auto* body = new QHBoxLayout;
    m_browser = new QTextBrowser(this);
    m_browser->setHtml(TextDiff::toHtml(TextDiff::diff(before, after)));
    body->addWidget(m_browser, 3);

    m_list = new QListWidget(this);
    for (int i = 0; i < m_hunks.size(); ++i) {
        const RevisionHunk& h = m_hunks.at(i);
        auto* item = new QListWidgetItem(QStringLiteral("块 %1 · 原 %2 行 → 新 %3 行")
                                             .arg(i + 1).arg(h.oldCount).arg(h.newLines.size()));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(h.canApply ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, i);
        if (!h.canApply) {
            item->setText(item->text() + QStringLiteral("（") + h.reason + QStringLiteral("）"));
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
        m_list->addItem(item);
    }
    body->addWidget(m_list, 2);
    root->addLayout(body);

    auto* actions = new QHBoxLayout;
    auto* allAccept = new QPushButton(QStringLiteral("全部接受"), this);
    auto* allReject = new QPushButton(QStringLiteral("全部拒绝"), this);
    connect(allAccept, &QPushButton::clicked, this, &RevisionDialog::acceptAll);
    connect(allReject, &QPushButton::clicked, this, &RevisionDialog::rejectAll);
    actions->addWidget(allAccept);
    actions->addWidget(allReject);
    actions->addStretch(1);
    root->addLayout(actions);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

QString RevisionDialog::mergedResult() const {
    QVector<RevisionHunk> hunks = m_hunks;
    for (int i = 0; i < m_list->count() && i < hunks.size(); ++i) {
        hunks[i].accepted = m_list->item(i)->checkState() == Qt::Checked;
    }
    return RevisionModel::apply(m_before, hunks);
}

void RevisionDialog::acceptAll() {
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem* item = m_list->item(i);
        if (item->flags() & Qt::ItemIsEnabled) item->setCheckState(Qt::Checked);
    }
}

void RevisionDialog::rejectAll() {
    for (int i = 0; i < m_list->count(); ++i) m_list->item(i)->setCheckState(Qt::Unchecked);
}

} // namespace paper
