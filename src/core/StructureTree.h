#pragma once

#include "StructureNode.h"

#include <QHash>
#include <QVector>

namespace paper {

/**
 * 不可变结构树：由 AstNode 生成，只记录区间与属性。
 *
 * 核心不变量：toSource(original) 在无编辑时必须逐字节等于 original。
 * 因为本树从不改写文本、也不持有自己的文本副本，这个不变量天然成立。
 */
class StructureTree {
public:
    StructureNodePtr root;
    QString source;             // 构建时的 canonical 源码快照（只读参考）

    /** id → 节点（非拥有指针，生命周期由 root 子树持有）。 */
    StructureNode* nodeById(const QString& id) const;
    const StructureNode* nodeByIdConst(const QString& id) const;

    /** 全部标题节点（按源码顺序，文档序）。 */
    QVector<StructureNode*> headings() const;
    QVector<const StructureNode*> headingsConst() const;

    /** 指定角色的节点（按源码顺序）。 */
    QVector<StructureNode*> nodesWithRole(StructureRole role) const;

    /** 根下的顶层节点。 */
    QVector<StructureNode*> topLevel() const;

    /**
     * 无损回写：无编辑时逐字节返回 original。
     * 结构树本身不执行编辑，编辑结果由 StructureCommands 产出的新源码交给 DocumentModel。
     */
    QString toSource(const QString& original) const;

    void rebuildIndex();

private:
    QHash<QString, StructureNode*> m_index;
    void collectById(StructureNode* node);
    void collectByRole(StructureNode* node, StructureRole role, QVector<StructureNode*>& out) const;
    void collectHeadings(StructureNode* node, QVector<StructureNode*>& out) const;
};

} // namespace paper
