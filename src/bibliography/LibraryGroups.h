#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

namespace PaperStudio::Bib {

/** 一个文献分组节点（最多两级：parentId 为空 = 顶级，否则父节点必须顶级）。 */
struct GroupNode {
    QString id;
    QString name;
    QString parentId;
    int order = 0;
};

/**
 * 分组树：纯逻辑模型，存旁车 JSON 的 groups 数组。
 * 约束：最多两级。三级父子直接拒绝。
 */
class LibraryGroups {
public:
    QList<GroupNode> nodes() const { return m_nodes; }
    void setNodes(const QList<GroupNode>& nodes) { m_nodes = nodes; }

    /** 新增分组；返回 false 表示 id 冲突或层级超过两级。 */
    bool add(const GroupNode& node, QString* error = nullptr);
    bool remove(const QString& id);
    bool rename(const QString& id, const QString& name);
    /** 移动节点到新父节点；parentId 为空表示移到顶级。 */
    bool move(const QString& id, const QString& parentId, QString* error = nullptr);

    bool contains(const QString& id) const;
    GroupNode find(const QString& id) const;
    QString parentOf(const QString& id) const;
    QList<GroupNode> children(const QString& parentId) const;
    QList<QString> flattenIds() const;
    int depth(const QString& id) const;  // 顶级 = 1，子级 = 2，不存在 = 0

    QJsonObject toJson() const;
    void fromJson(const QJsonObject& root);

private:
    QList<GroupNode> m_nodes;
};

} // namespace PaperStudio::Bib
