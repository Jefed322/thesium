#pragma once

#include "AstNode.h"
#include "StructureTree.h"

namespace paper {

/**
 * AST → 结构树适配器。
 * 只读取 AstNode 的区间/属性，绝不改写源码；未知结构降级为 RawBlock/RawInline。
 */
class StructureConverter {
public:
    static StructureTree fromAst(const AstNode::Ptr& ast, const QString& source);
    static StructureNodePtr convertNode(const AstNode* node, const QString& source);
};

} // namespace paper
