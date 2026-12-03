#pragma once

#include <QMap>
#include <QSharedPointer>
#include <QString>
#include <QVariant>
#include <QVector>

namespace paper {

/**
 * 结构角色（v5.3）：语义层，独立于扁平 Projection。
 * 只描述"这是什么"，不持有文本真相（真相仍是 DocumentModel 的 canonical 源码）。
 */
enum class StructureRole {
    Document,
    Heading,
    Paragraph,
    ListBlock,
    ListItem,
    Table,
    Figure,
    Citation,
    Reference,
    Label,
    MathInline,
    MathDisplay,
    RawInline,
    RawBlock,
};

QString structureRoleName(StructureRole role);

/** 是否允许结构化编辑；opaque/原样片段一律禁止。 */
bool structureRoleEditable(StructureRole role);

struct StructureNode;
using StructureNodePtr = QSharedPointer<StructureNode>;

/**
 * 结构节点：区间 + 属性 + 角色，不重写任何源码文本。
 * id 直接复用 AstNode 的 stableId，跨编辑稳定。
 */
struct StructureNode {
    QString id;
    StructureRole role = StructureRole::Paragraph;
    int sourceStart = 0;
    int sourceEnd = 0;

    /** 可编辑属性（cmd/level/env/path/width/keys/colorHex/sizePt/colspec 等）。 */
    QMap<QString, QVariant> props;

    /** 可编辑文本区间；仅非 opaque 节点填写，[-1,-1] 表示文本不可直接编辑。 */
    QString editableText;
    int textStart = -1;
    int textEnd = -1;

    bool opaque = false;
    QVector<StructureNodePtr> children;

    bool contains(int offset) const { return offset >= sourceStart && offset < sourceEnd; }
    const StructureNode* deepestAt(int offset) const;
};

} // namespace paper
