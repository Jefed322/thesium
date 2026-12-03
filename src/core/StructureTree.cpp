#include "StructureTree.h"

#include <algorithm>

namespace paper {

void StructureTree::collectById(StructureNode* node) {
    if (!node) return;
    if (!node->id.isEmpty()) m_index.insert(node->id, node);
    for (const auto& child : node->children) collectById(child.data());
}

void StructureTree::rebuildIndex() {
    m_index.clear();
    collectById(root.data());
}

StructureNode* StructureTree::nodeById(const QString& id) const {
    return m_index.value(id, nullptr);
}

const StructureNode* StructureTree::nodeByIdConst(const QString& id) const {
    return m_index.value(id, nullptr);
}

void StructureTree::collectHeadings(StructureNode* node, QVector<StructureNode*>& out) const {
    if (!node) return;
    if (node->role == StructureRole::Heading && !node->opaque) out.append(node);
    // 按源码起点排序需要遍历后统一排序；这里先按文档序收集。
    for (const auto& child : node->children) collectHeadings(child.data(), out);
}

QVector<StructureNode*> StructureTree::headings() const {
    QVector<StructureNode*> out;
    collectHeadings(root.data(), out);
    std::sort(out.begin(), out.end(), [](StructureNode* a, StructureNode* b) {
        return a->sourceStart < b->sourceStart;
    });
    return out;
}

QVector<const StructureNode*> StructureTree::headingsConst() const {
    QVector<const StructureNode*> out;
    for (StructureNode* n : headings()) out.append(n);
    return out;
}

void StructureTree::collectByRole(StructureNode* node, StructureRole role,
                                  QVector<StructureNode*>& out) const {
    if (!node) return;
    if (node->role == role) out.append(node);
    for (const auto& child : node->children) collectByRole(child.data(), role, out);
}

QVector<StructureNode*> StructureTree::nodesWithRole(StructureRole role) const {
    QVector<StructureNode*> out;
    collectByRole(root.data(), role, out);
    std::sort(out.begin(), out.end(), [](StructureNode* a, StructureNode* b) {
        return a->sourceStart < b->sourceStart;
    });
    return out;
}

QVector<StructureNode*> StructureTree::topLevel() const {
    QVector<StructureNode*> out;
    if (!root) return out;
    for (const auto& child : root->children) out.append(child.data());
    return out;
}

QString StructureTree::toSource(const QString& original) const {
    Q_UNUSED(this);
    return original;
}

} // namespace paper
