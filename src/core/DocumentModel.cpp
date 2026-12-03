#include "DocumentModel.h"

#include <QRegularExpression>

namespace paper {

DocumentModel::DocumentModel(const QString& source)
    : m_source(source), m_map(source, nullptr), m_dirty(false) {
    m_ast = m_parser.parseFull(source);
    m_map = SourceMap(source, m_ast);
}

void DocumentModel::rebuildFrom(const QString& source) {
    m_source = source;
    m_ast = m_parser.parseFull(source);
    m_map = SourceMap(source, m_ast);
}

Projection DocumentModel::applyEdit(int pos, int removed, const QString& inserted,
                                    const QString& label, bool record) {
    pos = qBound(0, pos, m_source.size());
    removed = qBound(0, removed, m_source.size() - pos);

    const QString oldSource = m_source;
    const QString newSource = oldSource.left(pos) + inserted +
                              oldSource.mid(pos + removed);

    AstNode::Ptr newAst = m_parser.parseIncremental(
        newSource, m_ast, pos, removed, inserted.size());

    // 兜底：若结果异常（空 AST 但源码非空），退回全量解析，保证正确性
    if (newAst->children.isEmpty() && !newSource.isEmpty()) {
        newAst = m_parser.parseFull(newSource);
    }

    if (record) m_commands.push(oldSource, newSource, pos, label);

    m_source = newSource;
    m_ast = newAst;
    m_map = SourceMap(newSource, newAst);
    m_dirty = true;
    return m_map.projection();
}

void DocumentModel::replaceAll(const QString& newSource, const QString& label) {
    applyEdit(0, m_source.size(), newSource, label);
}

bool DocumentModel::applyProjectionRangeEdit(int projPos, int removedInProj,
                                             const QString& insertedText,
                                             QString* error, int* outSrcPos) {
    const Projection& p = m_map.projection();
    const int viewSize = p.viewText.size();
    if (error) error->clear();

    if (projPos < 0 || projPos > viewSize) {
        if (error) *error = QStringLiteral("编辑位置超出投影范围");
        return false;
    }
    removedInProj = qMax(0, qMin(removedInProj, viewSize - projPos));
    const int endProj = projPos + removedInProj;  // 右开区间，仅用于受保护节点相交判定

    // 受保护节点：删除区间相交或在节点内部插入都拒绝；紧贴芯片两端插入允许。
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (a.kind == RenderKind::Text) continue;
        const bool intersects = removedInProj > 0
            ? (projPos < a.viewEnd && endProj > a.viewStart)
            : (projPos >= a.viewStart && projPos < a.viewEnd);
        if (intersects) {
            if (error) {
                *error = QStringLiteral("占位/受保护节点（引用、公式、表格、图片）不可直接编辑，请使用专用编辑器");
            }
            return false;
        }
    }

    int srcPos = 0;
    if (projPos >= p.viewToSource.size()) {
        // 投影末尾插入：落在最后一个可见字符之后，而不是文档源码的最末尾。
        // 若最后可见字符属于受保护节点，则取该节点源码结束点。
        if (p.viewToSource.isEmpty()) {
            srcPos = 0;
        } else {
            const int lastProj = p.viewToSource.size() - 1;
            srcPos = p.viewToSource.value(lastProj, 0) + 1;
            for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
                const Anchor& a = it.value();
                if (a.kind == RenderKind::Text ||
                    lastProj < a.viewStart || lastProj >= a.viewEnd) continue;
                const AstNode* node = m_map.nodeById(it.key());
                if (node) srcPos = node->end;
                break;
            }
            // 完整文档外壳之后不是合法正文：即便投影里显示了末尾换行，
            // 可视化输入也应落在 \end{document} 之前，避免生成无法编译的源码。
            static const QRegularExpression endDocRe(
                QStringLiteral("\\\\end\\s*\\{\\s*document\\s*\\}"));
            int endDocPos = -1;
            QRegularExpressionMatchIterator matches = endDocRe.globalMatch(m_source);
            while (matches.hasNext()) endDocPos = matches.next().capturedStart();
            if (endDocPos >= 0 && srcPos > endDocPos) srcPos = endDocPos;
        }
    } else {
        srcPos = p.viewToSource.value(projPos, 0);
    }
    srcPos = qBound(0, srcPos, m_source.size());

    int srcRemoved = 0;
    if (removedInProj > 0) {
        // 不能取“下一个可见字符”的源码偏移：源码中存在不显示的外壳
        // （\begin{...}/\end{...}、导言区），那样会连带删除隐藏内容。
        // 正确口径是最后一个被删可见字符的源码偏移 + 1。
        const int lastProj = qMin(endProj - 1, p.viewToSource.size() - 1);
        const int lastSrc = p.viewToSource.value(lastProj, srcPos);
        srcRemoved = qMax(0, lastSrc - srcPos + 1);
        srcRemoved = qMin(srcRemoved, m_source.size() - srcPos);
    }

    applyEdit(srcPos, srcRemoved, insertedText, QStringLiteral("view-edit"));
    if (outSrcPos) *outSrcPos = srcPos + insertedText.size();
    return true;
}

bool DocumentModel::applyViewEdit(int viewPos, int removedInView,
                                  const QString& insertedText, QString* error,
                                  int* outSrcPos) {
    return applyProjectionRangeEdit(viewPos, removedInView, insertedText,
                                    error, outSrcPos);
}

bool DocumentModel::undo() {
    QString src;
    if (!m_commands.undo(&src)) return false;
    rebuildFrom(src);
    return true;
}

bool DocumentModel::redo() {
    QString src;
    if (!m_commands.redo(&src)) return false;
    rebuildFrom(src);
    return true;
}

} // namespace paper
