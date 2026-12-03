#pragma once

#include <QDialog>
#include <QList>
#include <QMap>
#include <QSet>

#include "CitationService.h"

class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace PaperStudio::Bib {
class LocalLibrary;
}

namespace paper {

/** 断链一键修复对话框：为每个缺失 key 选择替换条目或移除。 */
class CitationFixDialog : public QDialog {
    Q_OBJECT

public:
    struct Fix {
        QString from;
        QString to;
        bool remove = false;
    };

    explicit CitationFixDialog(const PaperStudio::Bib::HealthReport& report,
                               PaperStudio::Bib::LocalLibrary* library,
                               QWidget* parent = nullptr);

    QList<Fix> fixes() const;

private Q_SLOTS:
    void onMissingSelected();
    void onFilterChanged(const QString& text);
    void onReplace();
    void onRemove();
    void onAutoMatch();

private:
    void refreshCandidates();
    void refreshPreview();

    PaperStudio::Bib::LocalLibrary* m_library = nullptr;
    QStringList m_missingKeys;
    QMap<QString, QString> m_replacements;
    QSet<QString> m_removals;
    QListWidget* m_missingList = nullptr;
    QListWidget* m_candidateList = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QLabel* m_previewLabel = nullptr;
    QPushButton* m_replaceButton = nullptr;
    QPushButton* m_removeButton = nullptr;
    QDialogButtonBox* m_buttonBox = nullptr;
};

/** 只修改 \cite 片段内的 key；按从后往前替换，调用方可用 replaceAll 形成一次撤销。 */
QString applyCitationFixes(const QString& source,
                           const QList<CitationFixDialog::Fix>& fixes);

} // namespace paper
