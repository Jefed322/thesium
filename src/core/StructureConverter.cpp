#include "StructureConverter.h"

#include "NodeEditor.h"

namespace paper {

namespace {

StructureRole roleForType(NodeType type, const AstNode* node) {
    switch (type) {
    case NodeType::Document: return StructureRole::Document;
    case NodeType::Heading: return StructureRole::Heading;
    case NodeType::Table: return StructureRole::Table;
    case NodeType::Image: return StructureRole::Figure;
    case NodeType::Cite: return StructureRole::Citation;
    case NodeType::Ref: return StructureRole::Reference;
    case NodeType::Label: return StructureRole::Label;
    case NodeType::MathInline: return StructureRole::MathInline;
    case NodeType::MathDisplay: return StructureRole::MathDisplay;
    case NodeType::Item: return StructureRole::ListItem;
    case NodeType::Comment: return StructureRole::RawInline;
    case NodeType::Verbatim: return StructureRole::RawBlock;
    case NodeType::Opaque: return StructureRole::RawBlock;
    case NodeType::Environment: {
        const QString env = node && node->meta.contains(QStringLiteral("env"))
            ? node->meta.value(QStringLiteral("env")).toString() : QString();
        if (env == QStringLiteral("itemize") || env == QStringLiteral("enumerate")
            || env == QStringLiteral("description")) return StructureRole::ListBlock;
        return StructureRole::Paragraph;
    }
    case NodeType::Text:
    case NodeType::Emphasis:
    case NodeType::Styled:
    case NodeType::Caption:
    default:
        return StructureRole::Paragraph;
    }
}

} // namespace

StructureNodePtr StructureConverter::convertNode(const AstNode* node, const QString& source) {
    if (!node) return StructureNodePtr();

    auto out = StructureNodePtr::create();
    out->id = node->id;
    out->role = roleForType(node->type, node);
    out->sourceStart = node->start;
    out->sourceEnd = node->end;
    out->opaque = node->isOpaqueLike() || node->type == NodeType::Comment;

    // 属性：完整复制 AST meta（只读快照，不参与文本重写）。
    for (auto it = node->meta.constBegin(); it != node->meta.constEnd(); ++it) {
        out->props.insert(it.key(), it.value());
    }

    // 可编辑文本区间：与 NodeEditor::capability 保持一致，opaque 节点一律不可编辑。
    if (!out->opaque) {
        const NodeCapability cap = NodeEditor::capability(node, source);
        if (cap.textEditable && cap.textEnd > cap.textStart) {
            out->editableText = cap.text;
            out->textStart = cap.textStart;
            out->textEnd = cap.textEnd;
        }
    }

    for (const auto& child : node->children) {
        if (StructureNodePtr converted = convertNode(child.data(), source)) {
            out->children.append(converted);
        }
    }
    return out;
}

StructureTree StructureConverter::fromAst(const AstNode::Ptr& ast, const QString& source) {
    StructureTree tree;
    tree.source = source;
    tree.root = convertNode(ast.data(), source);
    tree.rebuildIndex();
    return tree;
}

} // namespace paper
