#pragma once

#include <QHash>
#include <QString>
#include <QVector>

namespace paper {
namespace task {

/** 单个文档的标签页状态，保存到 open_tabs 表。 */
struct DocumentTabState {
    QString mode = QStringLiteral("source"); // source / visual
    int sourceCursor = 0;
    int viewCursor = 0;
    qint64 lastOpenAt = 0;                   // 毫秒时间戳
};

/**
 * 可拷贝的纯数据结构：描述一次会话中打开的文档集合与各文档视图状态。
 * 既用于进程内传递，也通过 toJson/fromJson 持久化（TaskStore 另存于 open_tabs 表）。
 */
struct WorkspaceState {
    QVector<int> openDocumentIds;
    int activeDocumentId = 0;
    QHash<int, DocumentTabState> tabs;      // key 为 document id
    qint64 lastOpenAt = 0;                  // 整个工作区最后一次打开时间

    DocumentTabState tabState(int documentId) const;
    void setTabState(int documentId, const DocumentTabState& state);
    void clear();

    QString toJson() const;
    static WorkspaceState fromJson(const QString& json);
};

} // namespace task
} // namespace paper
