#pragma once

#include <QWidget>
#include <QVector>
#include <QFutureWatcher>

#include "BibEntry.h"
#include "LocalLibrary.h"
#include "SearchAdapter.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSplitter;
class QTextBrowser;
class QAction;

namespace paper { class BibGroupTree; }

namespace paper {

/**
 * 文献面板（MVP）：本地库检索 + 在线聚合检索 + 引用插入。
 *
 * 面板本身不持有文档模型：选中文献后发 citationKeysRequested，
 * 由 MainWindow 把 \cite{key} 落到源码光标处（源码仍是唯一真相）。
 * 在线检索在工作线程执行，避免同步网络请求阻塞 UI。
 */
class BibliographyPanel : public QWidget {
    Q_OBJECT

public:
    explicit BibliographyPanel(PaperStudio::Bib::LocalLibrary* library,
                               const QString& cachePath,
                               QWidget* parent = nullptr);
    ~BibliographyPanel() override;

    PaperStudio::Bib::LocalLibrary* library() const { return m_library; }

    /** 重新载入本地库列表（导入/入库后调用）。 */
    void refreshLocal();
    void setStatus(const QString& text);
    /** 启动/自动检查的非模态引用健康提示；空字符串表示清除。 */
    void setHealthHint(const QString& text);

    /** 由设置页注入：启用的在线数据源与缓存有效期。 */
    void setEnabledSources(const QStringList& sources);
    void setCacheTtlHours(int hours);
    /** 切换项目时更新检索缓存位置。 */
    void setCachePath(const QString& path) { m_cachePath = path; }
    /** 当前选中的引用格式 id（供全文引用显示同步使用）。 */
    QString currentStyleId() const;
    /** 当前选中条目的 key，按表格行序返回（供全文查找/复制等复用）。 */
    QStringList selectedKeys() const;
    /** 把高级检索/智能分组的结果回显到结果列表。 */
    void showQueryResult(const QStringList& keys, const QString& summary);
    /** 智能分组集合变化后重建分组树。 */
    void refreshSmartGroups();

Q_SIGNALS:
    void citationKeysRequested(const QStringList& keys);
    void healthCheckRequested();
    void fixCitationsRequested();
    /** 用户点击“更新引用格式”：把当前样式的引用显示同步到全文所有视图。 */
    void citationFormatRefreshRequested(const QString& styleId);
    void libraryChanged();
    /** 请求主窗口打开样式管理器 / 全文查找等全局功能。 */
    void styleManagerRequested();
    void fullTextRequested();
    /** 请求主窗口打开文献工具对话框；tab 对应 BibToolsDialog::Tab。 */
    void bibToolsRequested(int tab);

private Q_SLOTS:
    void onEditEntry();
    void onFindDuplicates();
    void onImportCenter();
    void onExportCenter();
    void onGroupSelected(const QString& groupId);
    void onSmartGroupSelected(const QString& id);
    void onBibToolsButton();
    void onEntriesDropped(const QStringList& keys, const QString& groupId);
    void onSortByColumn();
    void onCopyCiteKeys();
    void onSearch();
    void onSearchFinished();
    void onInsertCitation();
    void onAddToLibrary();
    void onCopyFormatted();
    void onStyleChanged();
    void onCompleteMetadata();
    void onMetadataFinished();
    void refreshListTexts();
    void onImportBbt();
    void onImportZotero();
    void updateButtons();
    void updateDetail();
    void onCopyBibtex();
    void onOpenLinkedResource();

private:
    enum class ItemKind { Local, Online };

    struct ItemData {
        ItemKind kind = ItemKind::Local;
        QString key;                                        // 本地条目 key
        PaperStudio::Bib::NormalizedRecord record;          // 在线归一化记录
    };

    struct SearchOutcome {
        QList<PaperStudio::Bib::NormalizedRecord> records;
        QMap<QString, QString> errors;
        QString fatal;
    };

    struct MetadataOutcome {
        QList<PaperStudio::Bib::NormalizedRecord> records;
        QString fatal;
    };

    /** 任意列表项 → BibEntry（在线项会生成 key，不入库）。 */
    PaperStudio::Bib::BibEntry entryFromItem(const ItemData& item, QString* error) const;

    /** 当前选中项 → BibEntry（在线项会生成 key，不入库）。 */
    PaperStudio::Bib::BibEntry entryForCurrentItem(bool* ok, QString* error) const;

    /** 把当前项加入本地库并保存，返回最终 key（含去重合并结果）。 */
    QString addCurrentToLibrary(bool* ok, QString* error);

    void fillItems(const QVector<ItemData>& items, const QString& summary);
    void updateFormatPreview();
    QString detailLink() const;

    PaperStudio::Bib::LocalLibrary* m_library = nullptr;
    BibGroupTree* m_groupTree = nullptr;
    QString m_activeGroupId;
    QString m_activeSmartGroupId;
    QString m_sortField;
    Qt::SortOrder m_sortOrder = Qt::AscendingOrder;
    QString m_cachePath;
    QStringList m_enabledSources;
    int m_cacheTtlHours = 1;
    QLineEdit* m_searchEdit = nullptr;
    QComboBox* m_sourceCombo = nullptr;
    QListWidget* m_resultList = nullptr;
    QTextBrowser* m_detailView = nullptr;
    QPushButton* m_copyBibtexButton = nullptr;
    QPushButton* m_openLinkButton = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_healthLabel = nullptr;
    QLabel* m_formatPreview = nullptr;
    QComboBox* m_styleCombo = nullptr;
    QPushButton* m_insertButton = nullptr;
    QPushButton* m_copyFormattedButton = nullptr;
    QPushButton* m_applyFormatButton = nullptr;
    QPushButton* m_addButton = nullptr;
    QPushButton* m_completeButton = nullptr;
    QVector<ItemData> m_items;
    QFutureWatcher<SearchOutcome>* m_searchWatcher = nullptr;
    QFutureWatcher<MetadataOutcome>* m_metadataWatcher = nullptr;
    QString m_metadataTargetKey;
    int m_metadataTargetRow = -1;
};

} // namespace paper
