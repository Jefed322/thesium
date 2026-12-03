#include "StructureNode.h"

namespace paper {

QString structureRoleName(StructureRole role) {
    switch (role) {
    case StructureRole::Document: return QStringLiteral("document");
    case StructureRole::Heading: return QStringLiteral("heading");
    case StructureRole::Paragraph: return QStringLiteral("paragraph");
    case StructureRole::ListBlock: return QStringLiteral("list");
    case StructureRole::ListItem: return QStringLiteral("list-item");
    case StructureRole::Table: return QStringLiteral("table");
    case StructureRole::Figure: return QStringLiteral("figure");
    case StructureRole::Citation: return QStringLiteral("citation");
    case StructureRole::Reference: return QStringLiteral("reference");
    case StructureRole::Label: return QStringLiteral("label");
    case StructureRole::MathInline: return QStringLiteral("math-inline");
    case StructureRole::MathDisplay: return QStringLiteral("math-display");
    case StructureRole::RawInline: return QStringLiteral("raw-inline");
    case StructureRole::RawBlock: return QStringLiteral("raw-block");
    }
    return QStringLiteral("unknown");
}

bool structureRoleEditable(StructureRole role) {
    switch (role) {
    case StructureRole::RawInline:
    case StructureRole::RawBlock:
        return false;
    default:
        return true;
    }
}

const StructureNode* StructureNode::deepestAt(int offset) const {
    if (!contains(offset)) return nullptr;
    const StructureNode* best = this;
    for (const auto& child : children) {
        if (!child) continue;
        const StructureNode* hit = child->deepestAt(offset);
        if (hit) best = hit;
    }
    return best;
}

} // namespace paper
