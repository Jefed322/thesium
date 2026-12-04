#pragma once

#include "CompileIssueAdvisor.h"
#include "CompileService.h"

#include <QDialog>

class QPushButton;
class QTextBrowser;

namespace paper {

/** 单击编译问题后弹出的中文详情与解决建议。 */
class IssueAdviceDialog : public QDialog {
    Q_OBJECT

public:
    explicit IssueAdviceDialog(QWidget* parent = nullptr);

    void setIssue(const CompileError& error, int userLine,
                  const QString& file, const IssueAdvice& advice);
    int userLine() const { return m_userLine; }

signals:
    void gotoRequested();

private slots:
    void copyAdvice();

private:
    QTextBrowser* m_body = nullptr;
    QPushButton* m_gotoButton = nullptr;
    IssueAdvice m_advice;
    CompileError m_error;
    int m_userLine = 0;
    QString m_file;
};

} // namespace paper
