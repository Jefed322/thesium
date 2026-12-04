#include "LibraryGroups.h"

#include <QJsonArray>
#include <QJsonValue>

namespace PaperStudio::Bib {

bool LibraryGroups::contains(const QString& id) const {
    if (id.isEmpty()) return false;
    for (const GroupNode& n : m_nodes) {
        if (n.id == id) return true;
    }
    return false;
}

GroupNode LibraryGroups::find(const QString& id) const {
    for (const GroupNode& n : m_nodes) {
        if (n.id == id) return n;
    }
    return {};
}

int LibraryGroups::depth(const QString& id) const {
    const GroupNode n = find(id);
    if (n.id.isEmpty()) return 0;
    if (n.parentId.isEmpty()) return 1;
    const GroupNode p = find(n.parentId);
    if (p.id.isEmpty() || !p.parentId.isEmpty()) return 0;
    return 2;
}

bool LibraryGroups::add(const GroupNode& node, QString* error) {
    if (node.id.isEmpty()) {
        if (error) *error = QStringLiteral("分组 id 不能为空");
        return false;
    }
    if (contains(node.id)) {
        if (error) *error = QStringLiteral("分组 id 已存在");
        return false;
    }
    if (!node.parentId.isEmpty()) {
        if (!contains(node.parentId)) {
            if (error) *error = QStringLiteral("父分组不存在");
            return false;
        }
        if (depth(node.parentId) != 1) {
            if (error) *error = QStringLiteral("最多支持两级分组");
            return false;
        }
    }
    GroupNode copy = node;
    if (copy.order == 0) copy.order = m_nodes.size();
    m_nodes << copy;
    return true;
}

bool LibraryGroups::remove(const QString& id) {
    // 删除父节点时，子节点提升为顶级，避免成为孤儿
    for (int i = m_nodes.size() - 1; i >= 0; --i) {
        if (m_nodes.at(i).id == id) {
            m_nodes.removeAt(i);
        } else if (m_nodes.at(i).parentId == id) {
            m_nodes[i].parentId.clear();
        }
    }
    return true;
}

bool LibraryGroups::rename(const QString& id, const QString& name) {
    if (name.trimmed().isEmpty()) return false;
    for (int i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes.at(i).id == id) {
            m_nodes[i].name = name.trimmed();
            return true;
        }
    }
    return false;
}

bool LibraryGroups::move(const QString& id, const QString& parentId, QString* error) {
    if (!contains(id)) {
        if (error) *error = QStringLiteral("分组不存在");
        return false;
    }
    if (id == parentId) {
        if (error) *error = QStringLiteral("不能将分组移动到自身");
        return false;
    }
    if (!parentId.isEmpty()) {
        if (!contains(parentId) || depth(parentId) != 1) {
            if (error) *error = QStringLiteral("最多支持两级分组");
            return false;
        }
        if (!find(id).parentId.isEmpty() && depth(id) == 2) {
            // 目标已是子级时不能再成为别人的父级
            for (const GroupNode& n : m_nodes) {
                if (n.parentId == id && !parentId.isEmpty()) {
                    if (error) *error = QStringLiteral("最多支持两级分组");
                    return false;
                }
            }
        }
    }
    for (int i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes.at(i).id == id) {
            m_nodes[i].parentId = parentId;
            return true;
        }
    }
    return false;
}

QString LibraryGroups::parentOf(const QString& id) const { return find(id).parentId; }

QList<GroupNode> LibraryGroups::children(const QString& parentId) const {
    QList<GroupNode> out;
    for (const GroupNode& n : m_nodes) {
        if (n.parentId == parentId) out << n;
    }
    return out;
}

QList<QString> LibraryGroups::flattenIds() const {
    QList<QString> out;
    for (const GroupNode& n : m_nodes) out << n.id;
    return out;
}

QJsonObject LibraryGroups::toJson() const {
    QJsonArray arr;
    for (const GroupNode& n : m_nodes) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), n.id);
        obj.insert(QStringLiteral("name"), n.name);
        obj.insert(QStringLiteral("parentId"), n.parentId);
        obj.insert(QStringLiteral("order"), n.order);
        arr.append(obj);
    }
    QJsonObject root;
    root.insert(QStringLiteral("groups"), arr);
    return root;
}

void LibraryGroups::fromJson(const QJsonObject& root) {
    m_nodes.clear();
    const QJsonArray arr = root.value(QStringLiteral("groups")).toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject obj = v.toObject();
        GroupNode n;
        n.id = obj.value(QStringLiteral("id")).toString();
        n.name = obj.value(QStringLiteral("name")).toString();
        n.parentId = obj.value(QStringLiteral("parentId")).toString();
        n.order = obj.value(QStringLiteral("order")).toInt();
        if (!n.id.isEmpty()) m_nodes << n;
    }
}

} // namespace PaperStudio::Bib
