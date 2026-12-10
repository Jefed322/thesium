#pragma once

#include <QDialog>

#include "LibraryQuery.h"
#include "SmartGroup.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTextBrowser;

namespace PaperStudio::Bib {
class LocalLibrary;
} // namespace PaperStudio::Bib

namespace paper {

/**
 * 文献工具对话框：把 v6.1.5-endnote.1 的四类后端能力接入界面。
 *
 * 1. 高级检索：构造 LibraryQuery 的完整筛选/排序条件并回显结果；
 * 2. 智能分组：编辑 SmartGroup 规则并持久化到旁车 meta；
 * 3. 同步与校验：外部 .bib 变更检测、三方合并、全库体检；
 * 4. 参考文献预览：按正文引用顺序生成列表并标出断链 key。
 *
 * 预览所需的正文源码由 MainWindow 在打开对话框时注入，保持
 * 「源码是唯一真相」的架构约束。
 */
class BibToolsDialog : public QDialog {
    Q_OBJECT

public:
    enum Tab {
        AdvancedSearch = 0,
        SmartGroups = 1,
        SyncValidate = 2,
        BibliographyPreview = 3
    };

    BibToolsDialog(PaperStudio::Bib::LocalLibrary* library,
                   const QString& sourceText,
                   const QString& styleId,
                   int initialTab = AdvancedSearch,
                   QWidget* parent = nullptr);

    /** 当前界面条件构造出的查询（供测试与外部复用）。 */
    PaperStudio::Bib::LibraryQuery buildQuery() const;
    /** 上一次「应用检索」命中的引用键。 */
    QStringList lastQueryKeys() const { return m_lastKeys; }

    void setSourceText(const QString& text);
    QString previewText() const;
    QStringList previewMissingKeys() const;

    /** 供测试直接触发（避免模态对话框在 offscreen 环境阻塞）。 */
    void applyQuery();
    void saveSmartGroup();
    void validateAll();
    void refreshPreview();

Q_SIGNALS:
    /** 用户确认把检索结果回显到文献面板。 */
    void queryAccepted(const QStringList& keys, const QString& summary);
    /** 库内容被合并/修改，请求刷新面板。 */
    void libraryMutated();
    /** 智能分组集合变化，请求刷新分组树。 */
    void smartGroupsChanged();

private Q_SLOTS:
    void onResetQuery();
    void onGroupSelectionChanged();
    void onDeleteSmartGroup();
    void onAddRule();
    void onRemoveRule();
    void onDetectExternalChange();
    void onMergeExternal();
    void onCopyPreview();

private:
    QWidget* buildSearchTab();
    QWidget* buildSmartGroupTab();
    QWidget* buildSyncTab();
    QWidget* buildPreviewTab();

    void refreshGroupList();
    void loadGroupIntoEditor(const QString& id);
    void refreshExternalState();
    QList<PaperStudio::Bib::SmartRule> collectRules(QString* error) const;

    PaperStudio::Bib::LocalLibrary* m_library = nullptr;
    QString m_sourceText;
    QString m_styleId;
    QTabWidget* m_tabs = nullptr;

    // ---- 高级检索 ----
    QLineEdit* m_phrasesEdit = nullptr;
    QComboBox* m_matchMode = nullptr;
    QComboBox* m_field = nullptr;
    QCheckBox* m_caseSensitive = nullptr;
    QComboBox* m_groupFilter = nullptr;
    QLineEdit* m_tagsEdit = nullptr;
    QSpinBox* m_minRating = nullptr;
    QComboBox* m_readFilter = nullptr;
    QSpinBox* m_yearFrom = nullptr;
    QSpinBox* m_yearTo = nullptr;
    QCheckBox* m_requireAttachment = nullptr;
    QCheckBox* m_onlyTrashed = nullptr;
    QComboBox* m_sort = nullptr;
    QComboBox* m_order = nullptr;
    QLabel* m_querySummary = nullptr;
    QStringList m_lastKeys;

    // ---- 智能分组 ----
    QListWidget* m_groupList = nullptr;
    QLineEdit* m_groupName = nullptr;
    QComboBox* m_groupJoin = nullptr;
    QTableWidget* m_rulesTable = nullptr;
    QLabel* m_groupHint = nullptr;
    QString m_editingGroupId;

    // ---- 同步与校验 ----
    QLabel* m_externalState = nullptr;
    QTextBrowser* m_syncReport = nullptr;
    QListWidget* m_validationList = nullptr;

    // ---- 参考文献预览 ----
    QTextBrowser* m_previewView = nullptr;
    QLabel* m_previewStatus = nullptr;
    QStringList m_previewMissing;
};

} // namespace paper
