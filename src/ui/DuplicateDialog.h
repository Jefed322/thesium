#pragma once

#include <QDialog>

#include "DuplicateFinder.h"
#include "BibEntry.h"

class QLabel;
class QListWidget;
class QPushButton;
class QTextBrowser;

namespace paper {

/** 查重结果动作。 */
struct DuplicateResolution {
    enum Action { Merge, TrashSecond, KeepBoth } action = KeepBoth;
    QString preferredKey;
    QString duplicateKey;
};

/** EndNote "Find Duplicates" 等价：左列重复对，右侧并排预览，用户选择处理方式。 */
class DuplicateDialog : public QDialog {
    Q_OBJECT
public:
    explicit DuplicateDialog(const QList<PaperStudio::Bib::BibEntry>& entries,
                             QWidget* parent = nullptr);

    QList<DuplicateResolution> resolutions() const;

private Q_SLOTS:
    void onPairSelected(int row);
    void onMerge();
    void onTrash();

private:
    void refreshPreview();
    QList<PaperStudio::Bib::DuplicatePair> m_pairs;
    QList<PaperStudio::Bib::BibEntry> m_entries;
    QList<DuplicateResolution> m_resolutions;
    QListWidget* m_pairList = nullptr;
    QTextBrowser* m_preview = nullptr;
    QLabel* m_summary = nullptr;
};

} // namespace paper
