#pragma once

#include <QString>
#include <QVector>
#include <QMap>
#include <QVariant>
#include <QSharedPointer>

namespace paper {

/** AST 节点类型。对应 spikes Python 版 ast_model.NodeType。 */
enum class NodeType {
    Document,
    Text,
    Heading,
    Emphasis,
    MathInline,
    MathDisplay,
    Environment,
    Cite,
    Ref,
    Label,
    Comment,
    Caption,    // 图/表标题（S1）
    Item,       // 列表项（S1）
    Styled,     // 行内字号/颜色包裹（{\fontsize...} / \textcolor）
    Table,      // tabular 表格（受保护对象芯片）
    Image,      // includegraphics 图片（受保护对象芯片）
    Opaque,     // 未知/不支持的 LaTeX 结构，逐字节无损保留
    Verbatim,   // 原样环境（tikzpicture 等），整体视为 opaque
};

QString nodeTypeName(NodeType t);
bool isRichType(NodeType t);

/**
 * AST 节点：源码的语义索引，非数据真相。
 * 真相始终是 DocumentModel 中的 canonical 源码字符串。
 */
struct AstNode {
    using Ptr = QSharedPointer<AstNode>;

    QString id;                 // stableId，跨编辑稳定
    NodeType type = NodeType::Text;
    int start = 0;              // 源码区间 [start, end)
    int end = 0;
    QVector<Ptr> children;
    QMap<QString, QVariant> meta;

    bool contains(int offset) const { return offset >= start && offset < end; }

    /** 返回包含 offset 的最深节点。 */
    const AstNode* deepestAt(int offset) const;

    /** 浅拷贝（保留 id、children 指针）。 */
    Ptr cloneShallow() const;

    /** 是否为源码片段型节点（opaque/verbatim）。 */
    bool isOpaqueLike() const;
};

/** 稳定 id 生成器：增量解析时复用未变节点 id，仅新节点取新 id。 */
class IdFactory {
public:
    explicit IdFactory(int start = 1) : m_serial(start) {}
    QString newId(NodeType t);
    static IdFactory fromAst(const AstNode::Ptr& root);

private:
    int m_serial;
};

} // namespace paper
