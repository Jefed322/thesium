#pragma once

#include "AstNode.h"
#include <QString>
#include <QVector>
#include <QMap>

namespace paper {

enum class RenderKind { Text, Placeholder, Opaque };

/** 逐字符语义样式（与 Projection::viewText 等长），供可视化视图叠加富文本样式。 */
struct CharStyle {
    QString colorHex;
    int sizePt = 0;
};

/** 节点在可视化视图中的锚点：视图区间 [viewStart, viewEnd) + 渲染种类 + 语义类型。 */
struct Anchor {
    int viewStart = 0;
    int viewEnd = 0;
    RenderKind kind = RenderKind::Opaque;
    NodeType type = NodeType::Text;   // 供可视化视图按语义应用样式（标题/强调/公式等）
    /** 仅用于段落对齐（center/flushleft 等外壳），不参与文本插入与节点命中。 */
    bool formattingOnly = false;
};

/**
 * 一次投影的结果：视图文本 + 双向逐字符映射 + 节点锚点。
 */
struct Projection {
    QString viewText;
    QVector<int> viewToSource;              // 视图字符 i -> 源码 offset
    QVector<int> sourceToView;              // 源码 offset j -> 视图位置
    QVector<CharStyle> charStyles;          // 视图字符 i 的语义样式
    QMap<QString, Anchor> anchors;          // nodeId -> 锚点
};

/**
 * SourceMap：源码 offset ↔ AST 节点 stableId ↔ 视图位置 三向映射。
 * 采用逐字符锚定，保证 opaque 片段无损、光标稳定。
 */
class SourceMap {
public:
    SourceMap(const QString& source, const AstNode::Ptr& ast);

    Projection rebuild();
    const Projection& projection() const { return m_projection; }

    int sourceCursorToView(int sourceOffset) const;
    int viewCursorToSource(int viewPos) const;

    const AstNode* nodeAtSource(int offset) const;
    /** 按 stableId 查找节点（可视化编辑入口）。 */
    const AstNode* nodeById(const QString& nodeId) const;
    bool hasAnchor(const QString& nodeId) const { return m_projection.anchors.contains(nodeId); }
    Anchor anchor(const QString& nodeId) const { return m_projection.anchors.value(nodeId); }

    /** source→view→source 光标往返是否稳定。 */
    bool cursorRoundtripStable(int offset) const;

private:
    struct EmitContext {
        Projection proj;
        QStringList out;
        QVector<int> v2s;
        QVector<int> s2v;
        QVector<CharStyle> styleStack;
        int charCursor = 0;
        const QString* source = nullptr;
    };

    /** 导言区（document 环境之前）结束位置；0 表示无导言区。 */
    int preambleEnd() const;

    void renderNode(const AstNode::Ptr& node, EmitContext& ctx) const;
    // 注意：不能命名为 emit —— Qt 将 emit 定义为宏（signals/slots）
    void emitText(EmitContext& ctx, const QString& text, int srcStart,
              RenderKind kind, const QString& nodeId,
              NodeType type = NodeType::Text,
              const QVector<int>& charSrc = QVector<int>()) const;

    QString m_source;
    AstNode::Ptr m_ast;
    Projection m_projection;
};

} // namespace paper
