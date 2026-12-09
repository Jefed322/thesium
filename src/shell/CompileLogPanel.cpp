#include "CompileLogPanel.h"

#include "CompileIssueAdvisor.h"
#include "IssueAdviceDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSize>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace paper {

CompileLogPanel::CompileLogPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("compileLogPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_summary = new QLabel(QStringLiteral("尚未编译"), this);
    m_summary->setObjectName(QStringLiteral("compileLogSummary"));
    root->addWidget(m_summary);

    auto* toolbar = new QHBoxLayout();
    toolbar->setContentsMargins(6, 2, 6, 2);
    toolbar->setSpacing(6);
    m_filter = new QComboBox(this);
    m_filter->setObjectName(QStringLiteral("compileIssueFilter"));
    m_filter->addItem(QStringLiteral("全部"), QStringLiteral("all"));
    m_filter->addItem(QStringLiteral("仅错误"), QStringLiteral("error"));
    m_filter->addItem(QStringLiteral("仅警告"), QStringLiteral("warning"));
    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("compileIssueSearch"));
    m_search->setPlaceholderText(QStringLiteral("搜索问题（消息 / 文件 / 行号）"));
    m_copyButton = new QPushButton(QStringLiteral("复制问题"), this);
    m_copyButton->setObjectName(QStringLiteral("compileIssueCopy"));
    m_copyLogButton = new QPushButton(QStringLiteral("复制日志"), this);
    m_copyLogButton->setObjectName(QStringLiteral("compileLogCopy"));
    m_copyLogButton->setToolTip(QStringLiteral("复制完整编译日志（不截断）"));
    m_openLogButton = new QPushButton(QStringLiteral("打开日志文件"), this);
    m_openLogButton->setObjectName(QStringLiteral("compileLogOpenFile"));
    m_openLogButton->setEnabled(false);
    m_gotoButton = new QPushButton(QStringLiteral("定位"), this);
    m_gotoButton->setObjectName(QStringLiteral("compileIssueGoto"));
    m_filterSummary = new QLabel(this);
    m_filterSummary->setObjectName(QStringLiteral("compileIssueCount"));
    toolbar->addWidget(m_filter);
    toolbar->addWidget(m_search, 1);
    toolbar->addWidget(m_gotoButton);
    toolbar->addWidget(m_copyButton);
    toolbar->addWidget(m_copyLogButton);
    toolbar->addWidget(m_openLogButton);
    toolbar->addWidget(m_filterSummary);
    root->addLayout(toolbar);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("compileLogTabs"));
    m_tabs = tabs;
    m_errors = new QListWidget(tabs);
    m_errors->setObjectName(QStringLiteral("compileErrorList"));
    m_errors->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_errors->setWordWrap(true);
    m_errors->setSpacing(2);
    m_log = new QPlainTextEdit(tabs);
    m_log->setObjectName(QStringLiteral("compileLogText"));
    m_log->setReadOnly(true);
    tabs->addTab(m_errors, QStringLiteral("问题"));
    tabs->addTab(m_log, QStringLiteral("日志"));
    root->addWidget(tabs);

    connect(m_errors, &QListWidget::itemClicked,
            this, &CompileLogPanel::onErrorClicked);
    connect(m_errors, &QListWidget::itemDoubleClicked,
            this, &CompileLogPanel::onErrorDoubleClicked);
    connect(m_filter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CompileLogPanel::refreshList);
    connect(m_search, &QLineEdit::textChanged, this, &CompileLogPanel::refreshList);
    connect(m_copyButton, &QPushButton::clicked, this, &CompileLogPanel::copySelected);
    connect(m_copyLogButton, &QPushButton::clicked, this, &CompileLogPanel::copyLog);
    connect(m_openLogButton, &QPushButton::clicked, this, &CompileLogPanel::openLogFile);
    connect(m_gotoButton, &QPushButton::clicked, this, &CompileLogPanel::activateSelected);
}

void CompileLogPanel::setResult(const CompileResult& result, int lineOffset) {
    m_ok = result.ok;
    m_durationMs = result.durationMs;
    m_lineOffset = lineOffset;
    if (m_adviceDialog) m_adviceDialog->close();
    m_log->setPlainText(result.log);
    m_rows.clear();
    m_rows.reserve(result.errors.size());
    for (const CompileError& error : result.errors) {
        IssueRow row;
        row.error = error.kind == QStringLiteral("error");
        row.userLine = error.line - lineOffset;
        row.file = error.file;
        row.message = error.message;
        m_rows.append(row);
    }
    // 编译没跑起来（引擎缺失、缓存目录不可写、进程 panic 等）时，
    // 日志里往往一条可解析的文档错误都没有 —— 此时说「0 错误」是误导。
    m_engineFailure = !result.ok && m_rows.isEmpty();
    refreshList();
}

void CompileLogPanel::refreshList() {
    m_errors->clear();
    const QString mode = m_filter->currentData().toString();
    const QString needle = m_search->text().trimmed();
    int shown = 0;
    for (int i = 0; i < m_rows.size(); ++i) {
        const IssueRow& row = m_rows.at(i);
        if (mode == QStringLiteral("error") && !row.error) continue;
        if (mode == QStringLiteral("warning") && row.error) continue;
        CompileError error;
        error.file = row.file;
        error.line = row.userLine + m_lineOffset;
        error.message = row.message;
        error.kind = row.error ? QStringLiteral("error") : QStringLiteral("warning");
        const IssueAdvice advice = CompileIssueAdvisor::advise(error);
        if (!needle.isEmpty()) {
            const QString haystack = QStringLiteral("%1 %2 %3 %4")
                                         .arg(row.message, advice.translation, row.file,
                                              QString::number(row.userLine));
            if (!haystack.contains(needle, Qt::CaseInsensitive)) continue;
        }
        const QString location = row.userLine >= 1
                                     ? QStringLiteral("第 %1 行").arg(row.userLine)
                                     : QStringLiteral("编译日志（无源码行号）");
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  %2  %3%4\n   %5：%6")
                .arg(row.error ? QStringLiteral("×") : QStringLiteral("!"))
                .arg(location, row.message,
                     row.file.isEmpty() ? QString() : QStringLiteral("  [%1]").arg(row.file),
                     QStringLiteral("中文"), advice.translation));
        item->setData(Qt::UserRole, row.userLine);
        item->setData(Qt::UserRole + 1, i);
        item->setToolTip(QStringLiteral("%1\n\n%2\n\n单击查看中文解决建议")
                             .arg(advice.translation, advice.reason));
        item->setSizeHint(QSize(10, 56));
        m_errors->addItem(item);
        ++shown;
    }

    int errors = 0;
    int warnings = 0;
    for (const IssueRow& row : m_rows) {
        if (row.error) ++errors; else ++warnings;
    }
    QString summary;
    if (m_ok) {
        summary = QStringLiteral("编译成功 · %1 错误 · %2 警告 · %3 ms")
                      .arg(errors).arg(warnings).arg(m_durationMs);
    } else if (m_engineFailure) {
        // 6.1.2：不再显示「0 错误 0 警告」——那是引擎没启动，不是文档没问题。
        summary = QStringLiteral("引擎未能完成编译（非文档排版错误）· 完整输出见「日志」页");
    } else {
        summary = QStringLiteral("编译失败 · %1 错误 · %2 警告 · %3 ms")
                      .arg(errors).arg(warnings).arg(m_durationMs);
    }
    m_summary->setText(summary);
    m_summary->setToolTip(m_engineFailure
                              ? QStringLiteral("常见原因：宏包缓存目录不可写、引擎路径错误、"
                                               "网络不可用。点「复制日志」可把完整输出贴给开发者。")
                              : QString());
    m_filterSummary->setText(m_engineFailure
                                 ? QStringLiteral("无结构化问题 · 请查看「日志」页")
                                 : QStringLiteral("显示 %1 / %2 · 单击问题查看中文建议")
                                       .arg(shown).arg(m_rows.size()));
}

void CompileLogPanel::setLogFile(const QString& path) {
    m_logFilePath = path;
    if (m_openLogButton) m_openLogButton->setEnabled(!path.isEmpty());
}

void CompileLogPanel::showLogTab() {
    if (m_tabs) m_tabs->setCurrentWidget(m_log);
}

bool CompileLogPanel::engineFailure() const { return m_engineFailure; }

void CompileLogPanel::copyLog() {
    if (!m_log) return;
    QApplication::clipboard()->setText(m_log->toPlainText());
}

void CompileLogPanel::openLogFile() {
    if (m_logFilePath.isEmpty() || !QFileInfo::exists(m_logFilePath)) return;
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_logFilePath));
}

void CompileLogPanel::clear() {
    if (m_adviceDialog) m_adviceDialog->close();
    m_rows.clear();
    m_engineFailure = false;
    m_errors->clear();
    m_log->clear();
    m_summary->setText(QStringLiteral("尚未编译"));
    m_summary->setToolTip(QString());
    m_filterSummary->clear();
    m_ok = false;
    m_durationMs = 0;
}

int CompileLogPanel::visibleIssueCount() const { return m_errors->count(); }

int CompileLogPanel::errorCount() const {
    int count = 0;
    for (const IssueRow& row : m_rows) if (row.error) ++count;
    return count;
}

int CompileLogPanel::warningCount() const {
    int count = 0;
    for (const IssueRow& row : m_rows) if (!row.error) ++count;
    return count;
}

void CompileLogPanel::onErrorClicked(QListWidgetItem* item) {
    if (!item) return;
    const int index = item->data(Qt::UserRole + 1).toInt();
    if (index < 0 || index >= m_rows.size()) return;
    const IssueRow& row = m_rows.at(index);

    CompileError error;
    error.file = row.file;
    error.line = row.userLine + m_lineOffset;
    error.message = row.message;
    error.kind = row.error ? QStringLiteral("error") : QStringLiteral("warning");
    const IssueAdvice advice = CompileIssueAdvisor::advise(error);

    if (!m_adviceDialog) {
        m_adviceDialog = new IssueAdviceDialog(this);
        connect(m_adviceDialog, &IssueAdviceDialog::gotoRequested, this, [this]() {
            if (!m_adviceDialog) return;
            const int line = m_adviceDialog->userLine();
            if (line >= 1) emit errorActivated(line);
            m_adviceDialog->hide();
        });
    }
    m_adviceDialog->setIssue(error, row.userLine, row.file, advice);
    m_adviceDialog->show();
    m_adviceDialog->raise();
    m_adviceDialog->activateWindow();
}

void CompileLogPanel::onErrorDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    const int line = item->data(Qt::UserRole).toInt();
    if (line >= 1) emit errorActivated(line);
}

void CompileLogPanel::activateSelected() {
    auto* item = m_errors->currentItem();
    if (!item) return;
    const int line = item->data(Qt::UserRole).toInt();
    if (line >= 1) emit errorActivated(line);
}

void CompileLogPanel::copySelected() {
    QStringList lines;
    for (auto* item : m_errors->selectedItems()) lines.append(item->text());
    if (lines.isEmpty()) {
        for (int i = 0; i < m_errors->count(); ++i) lines.append(m_errors->item(i)->text());
    }
    if (lines.isEmpty()) return;
    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
}

} // namespace paper