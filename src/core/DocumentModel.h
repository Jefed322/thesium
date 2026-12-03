#pragma once

#include "AstNode.h"
#include "SourceMap.h"
#include "CommandStack.h"
#include "IncrementalParser.h"
#include <QString>

namespace paper {

/**
 * 文档模型：canonical 源码 + AST + SourceMap + 命令栈。
 * 核心不变量：source 永远是唯一真相；所有编辑最终落到 source。
 */
class DocumentModel {
public:
    explicit DocumentModel(const QString& source = QString());

    const QString& source() const { return m_source; }
    AstNode::Ptr ast() const { return m_ast; }
    SourceMap& sourceMap() { return m_map; }
    const SourceMap& sourceMap() const { return m_map; }
    CommandStack& commands() { return m_commands; }

    /** 源码侧编辑；返回更新后的投影。 */
    Projection applyEdit(int pos, int removed, const QString& inserted,
                         const QString& label = QStringLiteral("edit"),
                         bool record = true);

    void replaceAll(const QString& newSource,
                    const QString& label = QStringLiteral("replace"));

    /**
     * 投影侧编辑：区间为投影字符坐标 [projPos, projPos + removedInProj)。
     * 受保护节点（引用/公式/表格/图片等）与区间相交时拒绝，防止破坏 canonical 源码。
     * outSrcPos 回传编辑后的源码光标位置。
     */
    bool applyProjectionRangeEdit(int projPos, int removedInProj,
                                  const QString& insertedText,
                                  QString* error = nullptr,
                                  int* outSrcPos = nullptr);

    /** 视图侧编辑：参数沿用投影字符坐标；委托 applyProjectionRangeEdit。 */
    bool applyViewEdit(int viewPos, int removedInView, const QString& insertedText,
                       QString* error = nullptr, int* outSrcPos = nullptr);

    bool undo();
    bool redo();

    const Projection& project() const { return m_map.projection(); }
    bool isDirty() const { return m_dirty; }
    void markClean() { m_dirty = false; }

private:
    void rebuildFrom(const QString& source);

    QString m_source;
    AstNode::Ptr m_ast;
    SourceMap m_map;
    CommandStack m_commands;
    IncrementalParser m_parser;
    bool m_dirty = false;
};

} // namespace paper
