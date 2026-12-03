#pragma once

#include "AstNode.h"
#include <QString>
#include <QSet>

namespace paper {

/**
 * 受控 LaTeX 子集解析器 + 增量重解析。
 * 只解析受控子集，其余降级为 Opaque，逐字节保留。
 */
class IncrementalParser {
public:
    IncrementalParser();

    /** 全量解析，返回 DOCUMENT 根节点。 */
    AstNode::Ptr parseFull(const QString& source) const;

    /**
     * 增量重解析：编辑点在 [pos, pos+removed) -> inserted。
     * 只重建受影响区间，未受影响节点复用 stableId。
     */
    AstNode::Ptr parseIncremental(const QString& source,
                                  const AstNode::Ptr& oldAst,
                                  int editPos, int removed,
                                  int insertedLen) const;

private:
    struct Context {
        const QString* source = nullptr;
        IdFactory ids;
    };

    QVector<AstNode::Ptr> parseRange(Context& ctx, int start, int end) const;
    AstNode::Ptr parseCommand(Context& ctx, int start, int after,
                              int end, const QString& cmd) const;

    // 工具
    static int matchBraced(const QString& s, int pos, int end);
    static int matchEnv(const QString& s, int pos, int end, const QString& env);
    static int skipOptArgs(const QString& s, int pos, int end);
    static int findReparseAnchor(const AstNode::Ptr& ast, int editPos);

    AstNode::Ptr makeNode(Context& ctx, NodeType type, int start, int end,
                          const QMap<QString, QVariant>& meta = {},
                          const QVector<AstNode::Ptr>& children = {}) const;

    QSet<QString> m_headingCmds;
    QSet<QString> m_emphCmds;
    QSet<QString> m_opaqueEnvs;
    QSet<QString> m_safeEnvs;
};

} // namespace paper
