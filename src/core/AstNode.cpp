#include "AstNode.h"

namespace paper {

QString nodeTypeName(NodeType t) {
    switch (t) {
    case NodeType::Document:    return QStringLiteral("document");
    case NodeType::Text:        return QStringLiteral("text");
    case NodeType::Heading:     return QStringLiteral("heading");
    case NodeType::Emphasis:    return QStringLiteral("emphasis");
    case NodeType::MathInline:  return QStringLiteral("math_inline");
    case NodeType::MathDisplay: return QStringLiteral("math_display");
    case NodeType::Environment: return QStringLiteral("environment");
    case NodeType::Cite:        return QStringLiteral("cite");
    case NodeType::Ref:         return QStringLiteral("ref");
    case NodeType::Label:       return QStringLiteral("label");
    case NodeType::Comment:     return QStringLiteral("comment");
    case NodeType::Caption:     return QStringLiteral("caption");
    case NodeType::Item:        return QStringLiteral("item");
    case NodeType::Styled:      return QStringLiteral("styled");
    case NodeType::Table:       return QStringLiteral("table");
    case NodeType::Image:       return QStringLiteral("image");
    case NodeType::Opaque:      return QStringLiteral("opaque");
    case NodeType::Verbatim:    return QStringLiteral("verbatim");
    }
    return QStringLiteral("unknown");
}

bool isRichType(NodeType t) {
    switch (t) {
    case NodeType::Text:
    case NodeType::Heading:
    case NodeType::Emphasis:
    case NodeType::MathInline:
    case NodeType::MathDisplay:
    case NodeType::Cite:
    case NodeType::Ref:
    case NodeType::Label:
    case NodeType::Comment:
    case NodeType::Caption:
    case NodeType::Item:
    case NodeType::Styled:
        return true;
    default:
        return false;
    }
}

const AstNode* AstNode::deepestAt(int offset) const {
    for (const auto& c : children) {
        if (c && c->contains(offset)) {
            return c->deepestAt(offset);
        }
    }
    return this;
}

AstNode::Ptr AstNode::cloneShallow() const {
    auto p = Ptr::create();
    p->id = id;
    p->type = type;
    p->start = start;
    p->end = end;
    p->children = children;
    p->meta = meta;
    return p;
}

bool AstNode::isOpaqueLike() const {
    return type == NodeType::Opaque || type == NodeType::Verbatim;
}

QString IdFactory::newId(NodeType t) {
    return nodeTypeName(t) + QStringLiteral("-") + QString::number(m_serial++);
}

IdFactory IdFactory::fromAst(const AstNode::Ptr& root) {
    int maxSerial = 0;
    if (!root) return IdFactory(1);
    QVector<const AstNode*> stack{root.data()};
    while (!stack.isEmpty()) {
        const AstNode* n = stack.takeLast();
        const QString tail = n->id.section(QLatin1Char('-'), -1);
        bool ok = false;
        int v = tail.toInt(&ok);
        if (ok) maxSerial = qMax(maxSerial, v);
        for (const auto& c : n->children) {
            if (c) stack.append(c.data());
        }
    }
    return IdFactory(maxSerial + 1);
}

} // namespace paper
