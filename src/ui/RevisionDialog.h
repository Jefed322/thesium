#pragma once

#include "RevisionModel.h"

#include <QDialog>
#include <QVector>

class QListWidget;
class QTextBrowser;

namespace paper {

/** 文档比较与块级接受/拒绝；只产出完整源码，不写入修订标记。 */
class RevisionDialog : public QDialog {
public:
    RevisionDialog(const QString& before, const QString& after, QWidget* parent = nullptr);

    QString mergedResult() const;
    bool hasChanges() const { return !m_hunks.isEmpty(); }

private slots:
    void acceptAll();
    void rejectAll();

private:
    QString m_before;
    QVector<RevisionHunk> m_hunks;
    QListWidget* m_list = nullptr;
    QTextBrowser* m_browser = nullptr;
};

} // namespace paper
