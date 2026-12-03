#include "IncrementalParser.h"
#include <QRegularExpression>

namespace paper {

IncrementalParser::IncrementalParser() {
    m_headingCmds = {QStringLiteral("chapter"), QStringLiteral("section"),
                     QStringLiteral("subsection"), QStringLiteral("subsubsection"),
                     QStringLiteral("paragraph"), QStringLiteral("subparagraph")};
    m_emphCmds = {QStringLiteral("textbf"), QStringLiteral("emph"),
                  QStringLiteral("textit"), QStringLiteral("texttt"),
                  QStringLiteral("underline"), QStringLiteral("mathrm")};
    m_opaqueEnvs = {QStringLiteral("tikzpicture"), QStringLiteral("verbatim"),
                    QStringLiteral("verbatim*"), QStringLiteral("lstlisting"),
                    QStringLiteral("minted")};
    // document 必须是安全环境：否则整篇正文会被折叠成一个 Opaque 节点，
    // 可视化视图只剩一个黄色块（真实用户导入 tex 后反馈的显示错误）。
    m_safeEnvs = {QStringLiteral("document"),
                  QStringLiteral("itemize"), QStringLiteral("enumerate"),
                  QStringLiteral("description"), QStringLiteral("center"),
                  QStringLiteral("flushleft"), QStringLiteral("flushright"),
                  QStringLiteral("quote"), QStringLiteral("quotation"),
                  QStringLiteral("abstract"), QStringLiteral("figure"),
                  QStringLiteral("table"), QStringLiteral("equation"),
                  QStringLiteral("align"), QStringLiteral("align*"),
                  QStringLiteral("gather"), QStringLiteral("matrix"),
                  QStringLiteral("pmatrix")};
}

AstNode::Ptr IncrementalParser::makeNode(
    Context& ctx, NodeType type, int start, int end,
    const QMap<QString, QVariant>& meta,
    const QVector<AstNode::Ptr>& children) const {
    auto p = AstNode::Ptr::create();
    p->id = ctx.ids.newId(type);
    p->type = type;
    p->start = start;
    p->end = end;
    p->children = children;
    p->meta = meta;
    return p;
}

int IncrementalParser::matchBraced(const QString& s, int pos, int end) {
    if (pos >= end || s.at(pos) != QLatin1Char('{')) return -1;
    int depth = 0;
    int i = pos;
    while (i < end) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('\\')) { i += 2; continue; }
        if (ch == QLatin1Char('{')) ++depth;
        else if (ch == QLatin1Char('}')) {
            --depth;
            if (depth == 0) return i + 1;
        }
        ++i;
    }
    return -1;
}

int IncrementalParser::matchEnv(const QString& s, int pos, int end, const QString& env) {
    // S1 修复：深度计数处理同名嵌套环境（旧版单次 indexOf 会在内层 end 提前闭合）
    const QString beginTag = QStringLiteral("\\begin{%1}").arg(env);
    const QString endTag = QStringLiteral("\\end{%1}").arg(env);
    int depth = 1;
    int i = pos;
    while (i < end) {
        const int b = s.indexOf(beginTag, i);
        const int e = s.indexOf(endTag, i);
        if (e == -1 || e >= end) return -1;
        if (b != -1 && b < e && b < end) {
            ++depth;
            i = b + beginTag.size();
        } else {
            --depth;
            i = e + endTag.size();
            if (depth == 0) return i;
        }
    }
    return -1;
}

int IncrementalParser::skipOptArgs(const QString& s, int pos, int end) {
    int i = pos;
    while (i < end && s.at(i) == QLatin1Char('[')) {
        const int j = s.indexOf(QLatin1Char(']'), i + 1);
        if (j == -1 || j >= end) break;
        i = j + 1;
    }
    return i;
}

AstNode::Ptr IncrementalParser::parseFull(const QString& source) const {
    Context ctx;
    ctx.source = &source;
    ctx.ids = IdFactory(1);
    auto root = AstNode::Ptr::create();
    root->id = ctx.ids.newId(NodeType::Document);
    root->type = NodeType::Document;
    root->start = 0;
    root->end = source.size();
    root->children = parseRange(ctx, 0, source.size());
    return root;
}

QVector<AstNode::Ptr> IncrementalParser::parseRange(Context& ctx, int start, int end) const {
    const QString& s = *ctx.source;
    QVector<AstNode::Ptr> nodes;
    int i = start;
    int textStart = start;

    auto flushText = [&](int upto) {
        if (upto > textStart) {
            nodes.append(makeNode(ctx, NodeType::Text, textStart, upto));
        }
        textStart = upto;
    };

    static const QRegularExpression cmdToken(QStringLiteral("\\\\([A-Za-z@]+)"));

    while (i < end) {
        AstNode::Ptr matchedNode;
        int matchedEnd = -1;

        // 1) 行注释
        if (s.at(i) == QLatin1Char('%') && (i == 0 || s.at(i - 1) != QLatin1Char('\\'))) {
            const int j = s.indexOf(QLatin1Char('\n'), i);
            matchedEnd = (j == -1 || j > end) ? end : j;
            matchedNode = makeNode(ctx, NodeType::Comment, i, matchedEnd);
        }
        // 2) 显示公式 \[ ... \]
        else if (s.mid(i, 2) == QStringLiteral("\\[")) {
            const int j = s.indexOf(QStringLiteral("\\]"), i + 2);
            if (j != -1 && j + 2 <= end) {
                matchedEnd = j + 2;
                QMap<QString, QVariant> meta;
                meta.insert(QStringLiteral("delimiter"), QStringLiteral("display"));
                matchedNode = makeNode(ctx, NodeType::MathDisplay, i, matchedEnd, meta);
            }
        }
        // 3) 行内公式 $...$
        else if (s.at(i) == QLatin1Char('$') && (i == 0 || s.at(i - 1) != QLatin1Char('\\'))) {
            int j = i + 1;
            while (j < end) {
                if (s.at(j) == QLatin1Char('\\')) { j += 2; continue; }
                if (s.at(j) == QLatin1Char('$')) break;
                ++j;
            }
            if (j < end) {
                matchedEnd = j + 1;
                QMap<QString, QVariant> meta;
                meta.insert(QStringLiteral("delimiter"), QStringLiteral("inline"));
                matchedNode = makeNode(ctx, NodeType::MathInline, i, matchedEnd, meta);
            }
        }
        // 4) {\fontsize{N}{B}\selectfont ...} 行内字号组
        else if (s.at(i) == QLatin1Char('{')) {
            const int groupEnd = matchBraced(s, i, end);
            if (groupEnd > i) {
                static const QRegularExpression fontsizeGroup(
                    R"(^\\fontsize\{(\d+)\}\{(\d+)\}\\selectfont\s*)");
                const QString inner = s.mid(i + 1, groupEnd - i - 2);
                const QRegularExpressionMatch fm = fontsizeGroup.match(inner);
                if (fm.hasMatch()) {
                    const int contentStart = i + 1 + fm.capturedEnd();
                    const int contentEnd = groupEnd - 1;
                    QMap<QString, QVariant> meta;
                    meta.insert(QStringLiteral("sizePt"), fm.captured(1).toInt());
                    matchedNode = makeNode(ctx, NodeType::Styled, i, groupEnd, meta,
                                           parseRange(ctx, contentStart, contentEnd));
                    matchedEnd = groupEnd;
                }
            }
        }
        // 5) LaTeX 命令
        else if (s.at(i) == QLatin1Char('\\')) {
            QRegularExpressionMatch m = cmdToken.match(s, i);
            if (m.hasMatch() && m.capturedStart() == i) {
                const QString cmd = m.captured(1);
                int after = m.capturedEnd();
                auto res = parseCommand(ctx, i, after, end, cmd);
                if (res) {
                    matchedNode = res;
                    matchedEnd = res->end;
                }
            }
        }

        if (matchedNode && matchedEnd > i) {
            flushText(i);
            nodes.append(matchedNode);
            i = matchedEnd;
            textStart = i;
        } else {
            ++i;
        }
    }
    flushText(end);
    return nodes;
}

AstNode::Ptr IncrementalParser::parseCommand(Context& ctx, int start, int after,
                                             int end, const QString& cmd) const {
    const QString& s = *ctx.source;

    // \begin{env} ... \end{env}
    if (cmd == QStringLiteral("begin")) {
        static const QRegularExpression envName(QStringLiteral("\\{([^}]*)\\}"));
        QRegularExpressionMatch em = envName.match(s, after);
        if (!em.hasMatch()) return nullptr;
        const QString env = em.captured(1);
        const int bodyStart = em.capturedEnd();
        const int bodyEndFull = matchEnv(s, bodyStart, end, env);
        if (bodyEndFull == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_env"));
            meta.insert(QStringLiteral("env"), env);
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }

        if (m_opaqueEnvs.contains(env)) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("env"), env);
            return makeNode(ctx, NodeType::Verbatim, start, bodyEndFull, meta);
        }

        const QString endTag = QStringLiteral("\\end{%1}").arg(env);
        const int bodyEnd = bodyEndFull - endTag.size();

        // 表格整体作为受保护对象芯片：单元格内容由源码承载，不在投影里展开。
        if (env == QStringLiteral("tabular")) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("env"), env);
            const int specEnd = matchBraced(s, bodyStart, bodyEnd);
            if (specEnd > bodyStart) {
                meta.insert(QStringLiteral("colspec"), s.mid(bodyStart + 1, specEnd - bodyStart - 2));
            }
            return makeNode(ctx, NodeType::Table, start, bodyEndFull, meta);
        }

        if (m_safeEnvs.contains(env)) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("env"), env);
            return makeNode(ctx, NodeType::Environment, start, bodyEndFull, meta,
                            parseRange(ctx, bodyStart, bodyEnd));
        }

        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("reason"), QStringLiteral("unknown_env"));
        meta.insert(QStringLiteral("env"), env);
        return makeNode(ctx, NodeType::Opaque, start, bodyEndFull, meta);
    }

    // 章节命令
    if (m_headingCmds.contains(cmd)) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_heading"));
            meta.insert(QStringLiteral("cmd"), cmd);
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("cmd"), cmd);
        // level 由命令显式映射（QSet 无序，不能用 indexOf）
        static const QMap<QString, int> kLevels = {
            {QStringLiteral("chapter"), 1}, {QStringLiteral("section"), 2},
            {QStringLiteral("subsection"), 3}, {QStringLiteral("subsubsection"), 4},
            {QStringLiteral("paragraph"), 5}, {QStringLiteral("subparagraph"), 6}
        };
        meta.insert(QStringLiteral("level"), kLevels.value(cmd, 1));
        // 标题参数内可能误插入图片/表格。解析成子节点后，
        // SourceMap 才能在标题中把它们拆成可视化对象，而不是整段源码。
        QVector<AstNode::Ptr> children;
        if (argEnd > b + 1) children = parseRange(ctx, b + 1, argEnd - 1);
        return makeNode(ctx, NodeType::Heading, start, argEnd, meta, children);
    }

    // 强调命令
    if (m_emphCmds.contains(cmd)) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_emph"));
            meta.insert(QStringLiteral("cmd"), cmd);
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("cmd"), cmd);
        return makeNode(ctx, NodeType::Emphasis, start, argEnd, meta);
    }

    // \includegraphics[width=...]{path} 图片对象
    if (cmd == QStringLiteral("includegraphics")) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_includegraphics"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        const QString opt = s.mid(after, b - after);
        const int wStart = opt.indexOf(QStringLiteral("width="));
        QString width;
        if (wStart >= 0) {
            const int valueStart = wStart + QStringLiteral("width=").size();
            const int valueEnd = opt.indexOf(QLatin1Char(','), valueStart);
            width = (valueEnd < 0 ? opt.mid(valueStart) : opt.mid(valueStart, valueEnd - valueStart));
            width = width.trimmed();
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("path"), s.mid(b + 1, argEnd - b - 2));
        meta.insert(QStringLiteral("width"), width);
        return makeNode(ctx, NodeType::Image, start, argEnd, meta);
    }

    // \textcolor[HTML]{RRGGBB}{...} 行内颜色
    if (cmd == QStringLiteral("textcolor")) {
        const int b = skipOptArgs(s, after, end);
        const int colorEnd = matchBraced(s, b, end);
        if (colorEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_textcolor"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        const int contentEnd = matchBraced(s, colorEnd, end);
        if (contentEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_textcolor"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("colorHex"), s.mid(b + 1, colorEnd - b - 2));
        return makeNode(ctx, NodeType::Styled, start, contentEnd, meta,
                        parseRange(ctx, colorEnd + 1, contentEnd - 1));
    }

    // \cite{...}
    if (cmd == QStringLiteral("cite")) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_cite"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        const QStringList keys = s.mid(b + 1, argEnd - b - 2)
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("keys"), keys);
        return makeNode(ctx, NodeType::Cite, start, argEnd, meta);
    }

    // \caption[short]{long} — 图表标题（S1）
    if (cmd == QStringLiteral("caption")) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_caption"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("text"), s.mid(b + 1, argEnd - b - 2));
        return makeNode(ctx, NodeType::Caption, start, argEnd, meta);
    }

    // \item[label] — 列表项占位锚点（S1）
    if (cmd == QStringLiteral("item")) {
        const int b = skipOptArgs(s, after, end);
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("label"), b > after ? s.mid(after + 1, b - after - 2) : QString());
        return makeNode(ctx, NodeType::Item, start, b, meta);
    }

    // \label{...}
    if (cmd == QStringLiteral("label")) {
        const int argEnd = matchBraced(s, after, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_label"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("key"), s.mid(after + 1, argEnd - after - 2));
        return makeNode(ctx, NodeType::Label, start, argEnd, meta);
    }

    // \ref / \eqref / \cref / \Cref / \autoref
    if (cmd == QStringLiteral("ref") || cmd == QStringLiteral("eqref") ||
        cmd == QStringLiteral("cref") || cmd == QStringLiteral("Cref") ||
        cmd == QStringLiteral("autoref")) {
        const int b = skipOptArgs(s, after, end);
        const int argEnd = matchBraced(s, b, end);
        if (argEnd == -1) {
            QMap<QString, QVariant> meta;
            meta.insert(QStringLiteral("reason"), QStringLiteral("unclosed_ref"));
            return makeNode(ctx, NodeType::Opaque, start, end, meta);
        }
        QMap<QString, QVariant> meta;
        meta.insert(QStringLiteral("cmd"), cmd);
        meta.insert(QStringLiteral("key"), s.mid(b + 1, argEnd - b - 2));
        return makeNode(ctx, NodeType::Ref, start, argEnd, meta);
    }

    // 未知命令 → opaque，吞掉可选/必选参数，逐字节无损
    int nodeEnd = skipOptArgs(s, after, end);
    while (nodeEnd < end && s.at(nodeEnd) == QLatin1Char('{')) {
        const int ae = matchBraced(s, nodeEnd, end);
        if (ae == -1) break;
        nodeEnd = ae;
    }
    QMap<QString, QVariant> meta;
    meta.insert(QStringLiteral("reason"), QStringLiteral("unknown_cmd"));
    meta.insert(QStringLiteral("cmd"), cmd);
    return makeNode(ctx, NodeType::Opaque, start, nodeEnd, meta);
}

int IncrementalParser::findReparseAnchor(const AstNode::Ptr& ast, int editPos) {
    for (const auto& n : ast->children) {
        if ((n->start <= editPos && editPos < n->end) || editPos == n->end) {
            return n->start;
        }
    }
    if (!ast->children.isEmpty()) return ast->children.last()->start;
    return 0;
}

AstNode::Ptr IncrementalParser::parseIncremental(const QString& source,
                                                  const AstNode::Ptr& oldAst,
                                                  int editPos, int removed,
                                                  int insertedLen) const {
    Q_UNUSED(removed);
    const int newLen = source.size();
    Context ctx;
    ctx.source = &source;
    ctx.ids = IdFactory::fromAst(oldAst);

    const int anchor = findReparseAnchor(oldAst, editPos);

    QVector<AstNode::Ptr> children;
    // 头部未受影响区间复用原节点（含 stableId）
    for (const auto& n : oldAst->children) {
        if (n->end <= anchor) children.append(n);
    }
    // 尾部从 anchor 重解析
    children.append(parseRange(ctx, anchor, newLen));

    auto root = AstNode::Ptr::create();
    root->id = oldAst->id;
    root->type = NodeType::Document;
    root->start = 0;
    root->end = newLen;
    root->children = children;
    root->meta = oldAst->meta;
    return root;
}

} // namespace paper
