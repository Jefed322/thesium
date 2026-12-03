#include "StructureCommands.h"

#include "NodeEditor.h"

namespace paper {

namespace {

StructureEdit fail(const QString& message) {
    StructureEdit e;
    e.error = message;
    return e;
}

struct Target {
    const StructureNode* node = nullptr;
    const AstNode* ast = nullptr;
};

Target resolve(const StructureTree& tree, const AstNode* astRoot, const QString& nodeId) {
    Target t;
    t.node = tree.nodeByIdConst(nodeId);
    if (!t.node) return t;
    if (t.node->opaque || !structureRoleEditable(t.node->role)) return t;
    t.ast = StructureCommands::findAstNode(astRoot, nodeId);
    return t;
}

StructureEdit fromFormat(const FormatResult& r) {
    StructureEdit e;
    e.ok = r.ok;
    e.changed = r.changed;
    e.error = r.error;
    e.newSource = r.newSource;
    e.cursorAfter = r.cursorAfter;
    e.label = r.label;
    return e;
}

StructureEdit fromEdits(const QString& source, const QVector<NodeEdit>& edits,
                        const QString& label) {
    StructureEdit e;
    for (const NodeEdit& edit : edits) {
        if (!edit.ok) return fail(edit.error);
    }
    if (edits.isEmpty()) return fail(QStringLiteral("无可编辑属性"));
    int cursor = -1;
    e.newSource = NodeEditor::applyEdits(source, edits, &cursor);
    e.ok = true;
    e.changed = (e.newSource != source);
    e.cursorAfter = cursor;
    e.label = label;
    return e;
}

} // namespace

const AstNode* StructureCommands::findAstNode(const AstNode* root, const QString& id) {
    if (!root) return nullptr;
    if (root->id == id) return root;
    for (const auto& child : root->children) {
        if (const AstNode* hit = findAstNode(child.data(), id)) return hit;
    }
    return nullptr;
}

StructureEdit StructureCommands::setHeadingLevel(const QString& source, const StructureTree& tree,
                                                 const AstNode* astRoot, const QString& nodeId,
                                                 int level) {
    const Target t = resolve(tree, astRoot, nodeId);
    if (!t.node) return fail(QStringLiteral("结构节点不存在或不可编辑"));
    if (t.node->role != StructureRole::Heading) return fail(QStringLiteral("目标不是标题节点"));
    if (level < 0 || level > 6) return fail(QStringLiteral("标题层级须为 0..6"));
    return fromFormat(FormatCommands::setHeading(source, t.node->sourceStart,
                                                  t.node->sourceEnd - t.node->sourceStart,
                                                  level));
}

StructureEdit StructureCommands::setImageWidth(const QString& source, const StructureTree& tree,
                                               const AstNode* astRoot, const QString& nodeId,
                                               const QString& width) {
    const Target t = resolve(tree, astRoot, nodeId);
    if (!t.node || !t.ast) return fail(QStringLiteral("结构节点不存在或不可编辑"));
    if (t.node->role != StructureRole::Figure) return fail(QStringLiteral("目标不是图片节点"));
    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        source, t.ast, QStringLiteral("width"), width);
    return fromEdits(source, edits, QStringLiteral("structure-image-width"));
}

StructureEdit StructureCommands::setTableColSpec(const QString& source, const StructureTree& tree,
                                                 const AstNode* astRoot, const QString& nodeId,
                                                 const QString& colSpec) {
    const Target t = resolve(tree, astRoot, nodeId);
    if (!t.node || !t.ast) return fail(QStringLiteral("结构节点不存在或不可编辑"));
    if (t.node->role != StructureRole::Table) return fail(QStringLiteral("目标不是表格节点"));
    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        source, t.ast, QStringLiteral("envSpec"), colSpec);
    return fromEdits(source, edits, QStringLiteral("structure-table-colspec"));
}

StructureEdit StructureCommands::setCiteKeys(const QString& source, const StructureTree& tree,
                                             const AstNode* astRoot, const QString& nodeId,
                                             const QStringList& keys) {
    const Target t = resolve(tree, astRoot, nodeId);
    if (!t.node || !t.ast) return fail(QStringLiteral("结构节点不存在或不可编辑"));
    if (t.node->role != StructureRole::Citation) return fail(QStringLiteral("目标不是引用节点"));
    const QVector<NodeEdit> edits = NodeEditor::setProperty(
        source, t.ast, QStringLiteral("keys"), keys);
    return fromEdits(source, edits, QStringLiteral("structure-cite-keys"));
}

StructureEdit StructureCommands::replaceText(const QString& source, const StructureTree& tree,
                                             const AstNode* astRoot, const QString& nodeId,
                                             const QString& newText) {
    const Target t = resolve(tree, astRoot, nodeId);
    if (!t.node || !t.ast) return fail(QStringLiteral("结构节点不存在或不可编辑"));
    if (t.node->textStart < 0 || t.node->textEnd <= t.node->textStart) {
        return fail(QStringLiteral("该节点没有可编辑文本"));
    }
    const NodeEdit edit = NodeEditor::replaceText(source, t.ast, newText);
    if (!edit.ok) return fail(edit.error);
    StructureEdit e;
    e.ok = true;
    e.newSource = NodeEditor::applyEdits(source, QVector<NodeEdit>{edit}, &e.cursorAfter);
    e.changed = (e.newSource != source);
    e.label = edit.label;
    return e;
}

} // namespace paper
