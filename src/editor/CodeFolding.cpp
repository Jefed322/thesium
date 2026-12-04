#include "CodeFolding.h"

#include "AstNode.h"
#include "IncrementalParser.h"

#include <QRegularExpression>
#include <QSet>

namespace paper {

namespace {

int lineAt(const QString& source, int offset) {
    const int clamped = qBound(0, offset, source.size());
    return source.left(clamped).count(QLatin1Char('\n')) + 1;
}

void collect(const AstNode::Ptr& node, const QString& source, QVector<FoldRange>& out) {
    if (!node) return;
    if (node->type == NodeType::Environment
        && node->meta.value(QStringLiteral("reason")).toString().isEmpty()) {
        const int start = lineAt(source, node->start);
        const int end = lineAt(source, qMax(node->start, node->end - 1));
        if (end > start) {
            const QString env = node->meta.value(QStringLiteral("env")).toString();
            out.append({start, end, QStringLiteral("\\begin{%1} … \\end{%2}").arg(env, env)});
        }
    }
    for (const AstNode::Ptr& child : node->children) collect(child, source, out);
}

QVector<FoldRange> fallbackRanges(const QString& source) {
    QVector<FoldRange> out;
    QVector<QPair<QString, int>> stack;
    const QStringList lines = source.split(QLatin1Char('\n'));
    static const QRegularExpression beginRe(QStringLiteral("\\\\begin\\{([^}]+)\\}"));
    static const QRegularExpression endRe(QStringLiteral("\\\\end\\{([^}]+)\\}"));
    for (int i = 0; i < lines.size(); ++i) {
        const QRegularExpressionMatch begin = beginRe.match(lines.at(i));
        if (begin.hasMatch()) stack.append({begin.captured(1), i + 1});
        const QRegularExpressionMatch end = endRe.match(lines.at(i));
        if (end.hasMatch()) {
            for (int j = stack.size() - 1; j >= 0; --j) {
                if (stack.at(j).first == end.captured(1)) {
                    const int start = stack.at(j).second;
                    if (i + 1 > start) {
                        out.append({start, i + 1,
                                    QStringLiteral("\\begin{%1} … \\end{%2}")
                                        .arg(end.captured(1), end.captured(1))});
                    }
                    stack.remove(j);
                    break;
                }
            }
        }
    }
    return out;
}

} // namespace

QVector<FoldRange> CodeFolding::ranges(const QString& source) {
    if (source.isEmpty()) return {};
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(source);
    QVector<FoldRange> out;
    collect(ast, source, out);
    QSet<QPair<int, int>> seen;
    QVector<FoldRange> unique;
    for (const FoldRange& range : out) {
        const auto key = qMakePair(range.startLine, range.endLine);
        if (!seen.contains(key)) {
            seen.insert(key);
            unique.append(range);
        }
    }
    if (!unique.isEmpty()) return unique;
    return fallbackRanges(source);
}

} // namespace paper
