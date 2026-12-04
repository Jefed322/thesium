#pragma once

#include "CompileService.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;

namespace paper {
class IssueAdviceDialog;

/**
 * v5.8 编译问题中心：把 CompileResult 结构化错误变成可筛选、可搜索、可复制、
 * 可跳转的问题列表；日志原文仍保留在“日志”页。
 */
class CompileLogPanel : public QWidget {
    Q_OBJECT

public:
    explicit CompileLogPanel(QWidget* parent = nullptr);

    void setResult(const CompileResult& result, int lineOffset);
    void clear();

    int visibleIssueCount() const;
    int errorCount() const;
    int warningCount() const;

signals:
    void errorActivated(int userLine);

private slots:
    void onErrorClicked(QListWidgetItem* item);
    void onErrorDoubleClicked(QListWidgetItem* item);
    void refreshList();
    void copySelected();
    void activateSelected();

private:
    struct IssueRow {
        bool error = true;
        int userLine = 0;
        QString file;
        QString message;
    };

    QPlainTextEdit* m_log = nullptr;
    QListWidget* m_errors = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_filterSummary = nullptr;
    QComboBox* m_filter = nullptr;
    QLineEdit* m_search = nullptr;
    QPushButton* m_copyButton = nullptr;
    QPushButton* m_gotoButton = nullptr;
    IssueAdviceDialog* m_adviceDialog = nullptr;
    QVector<IssueRow> m_rows;
    int m_lineOffset = 0;
    bool m_ok = false;
    int m_durationMs = 0;
};

} // namespace paper