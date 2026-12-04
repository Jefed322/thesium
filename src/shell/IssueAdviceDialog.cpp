#include "IssueAdviceDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace paper {
namespace {

QString li(const QString& text) {
    return QStringLiteral("<li style='margin:4px 0;'>%1</li>").arg(text.toHtmlEscaped());
}

QString pre(const QString& text) {
    return QStringLiteral("<pre style='background:#F1F5F9;border:1px solid #CBD5E1;"
                          "border-radius:4px;padding:8px;margin:6px 0;white-space:pre-wrap;"
                          "font-family:Consolas,Monaco,monospace;color:#0F172A;'>%1</pre>")
        .arg(text.toHtmlEscaped());
}

} // namespace

IssueAdviceDialog::IssueAdviceDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("issueAdviceDialog"));
    setWindowTitle(QStringLiteral("问题详情与中文解决建议"));
    resize(640, 520);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    m_body = new QTextBrowser(this);
    m_body->setObjectName(QStringLiteral("issueAdviceBody"));
    m_body->setOpenExternalLinks(false);
    root->addWidget(m_body, 1);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    m_gotoButton = new QPushButton(QStringLiteral("定位源码"), this);
    m_gotoButton->setObjectName(QStringLiteral("issueAdviceGoto"));
    auto* copyButton = new QPushButton(QStringLiteral("复制建议"), this);
    copyButton->setObjectName(QStringLiteral("issueAdviceCopy"));
    auto* closeButton = new QPushButton(QStringLiteral("关闭"), this);
    closeButton->setObjectName(QStringLiteral("issueAdviceClose"));
    buttons->addWidget(m_gotoButton);
    buttons->addWidget(copyButton);
    buttons->addWidget(closeButton);
    root->addLayout(buttons);

    connect(m_gotoButton, &QPushButton::clicked, this, &IssueAdviceDialog::gotoRequested);
    connect(copyButton, &QPushButton::clicked, this, &IssueAdviceDialog::copyAdvice);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
}

void IssueAdviceDialog::setIssue(const CompileError& error, int userLine,
                                 const QString& file, const IssueAdvice& advice) {
    m_error = error;
    m_userLine = userLine;
    m_file = file;
    m_advice = advice;

    const QString location = userLine >= 1
        ? QStringLiteral("第 %1 行").arg(userLine)
        : QStringLiteral("编译日志（无源码行号）");
    setWindowTitle(QStringLiteral("%1 · %2").arg(advice.title, location));
    m_gotoButton->setEnabled(userLine >= 1);

    QString listHtml;
    for (const QString& step : advice.steps) listHtml += li(step);

    QString html = QStringLiteral(
        "<div style='color:#0F172A;font-family:\"Microsoft YaHei\",sans-serif;font-size:13px;'>"
        "<h2 style='margin:0 0 8px;color:#0F172A;'>%1</h2>"
        "<p style='margin:0 0 10px;color:#475569;'>%2%3</p>"
        "<h3 style='margin:12px 0 4px;color:#1D4ED8;'>中文解释</h3>"
        "<p style='margin:0;'>%4</p>"
        "<h3 style='margin:12px 0 4px;color:#1D4ED8;'>可能原因</h3>"
        "<p style='margin:0;'>%5</p>"
        "<h3 style='margin:12px 0 4px;color:#1D4ED8;'>解决步骤</h3>"
        "<ol style='margin:0;padding-left:22px;'>%6</ol>")
        .arg(advice.title.toHtmlEscaped(),
             location.toHtmlEscaped(),
             file.isEmpty() ? QString() : QStringLiteral(" · %1").arg(file).toHtmlEscaped(),
             advice.translation.toHtmlEscaped(),
             advice.reason.toHtmlEscaped(),
             listHtml);

    if (!advice.replacement.isEmpty()) {
        html += QStringLiteral("<h3 style='margin:12px 0 4px;color:#1D4ED8;'>%1</h3>")
                    .arg(advice.replacementLabel.toHtmlEscaped());
        html += pre(advice.replacement);
    }

    html += QStringLiteral("<h3 style='margin:12px 0 4px;color:#64748B;'>编译器原文</h3>");
    html += pre(error.message);
    html += QStringLiteral("</div>");
    m_body->setHtml(html);
}

void IssueAdviceDialog::copyAdvice() {
    QStringList lines;
    const QString location = m_userLine >= 1
        ? QStringLiteral("第 %1 行").arg(m_userLine)
        : QStringLiteral("编译日志（无源码行号）");
    lines << QStringLiteral("【%1】%2").arg(m_advice.title, location);
    if (!m_file.isEmpty()) lines << QStringLiteral("文件：%1").arg(m_file);
    lines << QStringLiteral("中文解释：%1").arg(m_advice.translation);
    lines << QStringLiteral("可能原因：%1").arg(m_advice.reason);
    for (int i = 0; i < m_advice.steps.size(); ++i) {
        lines << QStringLiteral("%1. %2").arg(i + 1).arg(m_advice.steps.at(i));
    }
    if (!m_advice.replacement.isEmpty()) {
        lines << QStringLiteral("%1：%2").arg(m_advice.replacementLabel, m_advice.replacement);
    }
    lines << QStringLiteral("编译器原文：%1").arg(m_error.message);
    QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
}

} // namespace paper
