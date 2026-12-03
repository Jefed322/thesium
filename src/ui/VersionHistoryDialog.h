#pragma once

#include <QDialog>
#include <QVector>

#include "VersionStore.h"

class QListWidget;
class QTextBrowser;
class QLabel;
class QPushButton;

namespace paper {

/**
 * 版本历史对话框：左侧版本列表，右侧与当前文档（或另一版本）的逐行差异。
 * 选中版本后可恢复（replaceAll，调用方负责提交到撤销栈），也可创建分支或三方合并。
 * 对话框只通过返回值把结果交给主窗口，不直接操作 DocumentModel。
 */
class VersionHistoryDialog : public QDialog {
    Q_OBJECT

public:
    explicit VersionHistoryDialog(paper::VersionStore* store, const QString& filePath,
                                  const QString& currentSource, QWidget* parent = nullptr);

    /** 用户点了“恢复”时返回被选中的版本；否则 id 为空。 */
    const paper::VersionRecord& restoredVersion() const { return m_restored; }

    /** 用户点了“合并到当前”并确认后返回 true；结果文本见 mergedResult()。 */
    bool hasMergeResult() const { return m_hasMergeResult; }
    QString mergedResult() const { return m_mergedResult; }
    /** 合并结果中冲突块数量（0 表示无冲突）。 */
    int mergeConflictCount() const { return m_mergeConflictCount; }

private slots:
    void onSelectionChanged();
    void onRestore();
    void onDelete();
    void onBranchFromSelection();
    void onMergeIntoCurrent();

private:
    void refreshList();
    void showDiff();
    /** 求选中版本与当前（main 分支）文档历史的共同祖先；找不到返回空 record。 */
    paper::VersionRecord findCommonBase(const paper::VersionRecord& selected) const;

    paper::VersionStore* m_store;
    QString m_filePath;
    QString m_currentSource;
    QVector<paper::VersionRecord> m_versions;

    QListWidget* m_list = nullptr;
    QTextBrowser* m_diffView = nullptr;
    QLabel* m_summary = nullptr;
    QPushButton* m_restoreButton = nullptr;
    QPushButton* m_deleteButton = nullptr;
    QPushButton* m_branchButton = nullptr;
    QPushButton* m_mergeButton = nullptr;
    paper::VersionRecord m_restored;

    bool m_hasMergeResult = false;
    QString m_mergedResult;
    int m_mergeConflictCount = 0;
};

} // namespace paper
