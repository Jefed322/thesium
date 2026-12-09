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
class QTabWidget;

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
    /** 指定日志落盘路径，供「打开日志文件」使用。 */
    void setLogFile(const QString& path);
    /** 切到「日志」页（编译失败时优先展示证据）。 */
    void showLogTab();
    void clear();

    int visibleIssueCount() const;
    int errorCount() const;
    int warningCount() const;
    /** 引擎未启动 / 崩溃，日志里没有任何可解析的文档错误。 */
    bool engineFailure() const;

signals:
    void errorActivated(int userLine);

private slots:
    void onErrorClicked(QListWidgetItem* item);
    void onErrorDoubleClicked(QListWidgetItem* item);
    void refreshList();
    void copySelected();
    void copyLog();
    void openLogFile();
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
    QTabWidget* m_tabs = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_filterSummary = nullptr;
    QComboBox* m_filter = nullptr;
    QLineEdit* m_search = nullptr;
    QPushButton* m_copyButton = nullptr;
    QPushButton* m_copyLogButton = nullptr;
    QPushButton* m_openLogButton = nullptr;
    QPushButton* m_gotoButton = nullptr;
    IssueAdviceDialog* m_adviceDialog = nullptr;
    QVector<IssueRow> m_rows;
    QString m_logFilePath;
    int m_lineOffset = 0;
    bool m_ok = false;
    // 引擎级失败：编译没跑起来（缓存目录不可写、进程崩溃等），与文档排版错误区分。
    bool m_engineFailure = false;
    int m_durationMs = 0;
};

} // namespace paper