#pragma once

#include "StructureNode.h"

#include <QMap>
#include <QSet>
#include <QTreeWidget>

namespace paper {

class StructureTree;

/**
 * 全文导航器：从 StructureTree 生成标题/引用/公式/图表/标签分组，
 * 并列出引用断链与编译错误行。两套 Shell 各持一份。
 * 点击普通条目携带 stableId + 源码 offset；点击错误行携带行号。
 */
class ChapterOutline : public QTreeWidget {
    Q_OBJECT

public:
    explicit ChapterOutline(QWidget* parent = nullptr);

    /** 兼容旧接口：仅显示标题。 */
    void setHeadings(const QVector<StructureNode*>& headings);

    /** v5.5 全文导航：missing 为 key → 行号；compileErrors 为 1-based 行号。 */
    void setFullStructure(const StructureTree& tree,
                          const QMap<QString, QList<int>>& missing,
                          const QSet<int>& compileErrors);

    /** 按文本/id 过滤（大小写不敏感），空串清除过滤。 */
    void setFilter(const QString& text);

signals:
    void nodeActivated(const QString& nodeId, int sourceOffset);
    void lineActivated(int line);

private slots:
    void onItemActivated(QTreeWidgetItem* item, int column);

private:
    QString m_filter;
};

} // namespace paper
