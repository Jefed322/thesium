#pragma once

#include "AstNode.h"
#include "FormatCommands.h"
#include "StructureTree.h"

#include <QStringList>

namespace paper {

/** 结构命令结果：只生成 newSource，由调用方交给 DocumentModel 单步提交。 */
struct StructureEdit {
    bool ok = false;
    bool changed = false;
    QString error;
    QString newSource;
    int cursorAfter = -1;
    QString label = QStringLiteral("structure");
};

/**
 * 结构化编辑编译层：把"对结构树节点的操作"翻译为源码区间替换。
 * 复用 FormatCommands / NodeEditor 的纯函数，不持有 DocumentModel。
 * opaque 节点一律拒绝（白名单为空）。
 */
class StructureCommands {
public:
    /** 在 AST 中按 stableId 查找节点。 */
    static const AstNode* findAstNode(const AstNode* root, const QString& id);

    /** 设置标题层级（0 = 转正文）。 */
    static StructureEdit setHeadingLevel(const QString& source, const StructureTree& tree,
                                         const AstNode* astRoot, const QString& nodeId, int level);

    /** 修改 \includegraphics 的宽度（如 "0.8\textwidth"）。 */
    static StructureEdit setImageWidth(const QString& source, const StructureTree& tree,
                                       const AstNode* astRoot, const QString& nodeId,
                                       const QString& width);

    /** 修改 tabular 列格式。 */
    static StructureEdit setTableColSpec(const QString& source, const StructureTree& tree,
                                         const AstNode* astRoot, const QString& nodeId,
                                         const QString& colSpec);

    /** 修改 \cite 的 key 列表。 */
    static StructureEdit setCiteKeys(const QString& source, const StructureTree& tree,
                                     const AstNode* astRoot, const QString& nodeId,
                                     const QStringList& keys);

    /** 替换节点的可编辑文本（裸 } 自动转义）。 */
    static StructureEdit replaceText(const QString& source, const StructureTree& tree,
                                     const AstNode* astRoot, const QString& nodeId,
                                     const QString& newText);
};

} // namespace paper
