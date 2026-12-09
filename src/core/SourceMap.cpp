#include "SourceMap.h"
#include "RevisionCodec.h"

namespace paper {

namespace {

/** 导言区/技术命令：类 Word 视图中不显示，源码仍完整保留。 */
bool isTechnicalCommand(const QString& cmd) {
    static const QStringList kHidden = {
        QStringLiteral("documentclass"), QStringLiteral("usepackage"),
        QStringLiteral("geometry"), QStringLiteral("hypersetup"),
        QStringLiteral("title"), QStringLiteral("author"), QStringLiteral("date"),
        QStringLiteral("maketitle"), QStringLiteral("newcommand"),
        QStringLiteral("renewcommand"), QStringLiteral("providecommand"),
        QStringLiteral("def"), QStringLiteral("setlength"),
        QStringLiteral("addtolength"), QStringLiteral("pagestyle"),
        QStringLiteral("bibliographystyle"), QStringLiteral("bibliography"),
        // 纯排版/计数命令：类 Word 视图隐藏，源码仍完整保留、无损往返。
        QStringLiteral("vspace"), QStringLiteral("hspace"),
        QStringLiteral("vskip"), QStringLiteral("hskip"),
        QStringLiteral("small"), QStringLiteral("footnotesize"),
        QStringLiteral("scriptsize"), QStringLiteral("normalsize"),
        QStringLiteral("large"), QStringLiteral("Large"), QStringLiteral("LARGE"),
        QStringLiteral("huge"), QStringLiteral("Huge"),
        QStringLiteral("noindent"), QStringLiteral("indent"),
        QStringLiteral("setcounter"), QStringLiteral("addtocounter"),
        QStringLiteral("par"), QStringLiteral("bigskip"),
        QStringLiteral("medskip"), QStringLiteral("smallskip"),
        QStringLiteral("centering"), QStringLiteral("raggedright"),
        QStringLiteral("raggedleft"), QStringLiteral("newpage"),
        QStringLiteral("clearpage"), QStringLiteral("linebreak"),
        QStringLiteral("pagebreak"), QStringLiteral("protect"),
        QStringLiteral("bibitem")
    };
    return kHidden.contains(cmd);
}

} // namespace

SourceMap::SourceMap(const QString& source, const AstNode::Ptr& ast)
    : m_source(source), m_ast(ast) {
    rebuild();
}

void SourceMap::emitText(EmitContext& ctx, const QString& text, int srcStart,
                     RenderKind kind, const QString& nodeId, NodeType type,
                     const QVector<int>& charSrc) const {
    const int vs = ctx.charCursor;
    ctx.out.append(text);

    QVector<int> anchors = charSrc;
    if (anchors.isEmpty()) {
        anchors.reserve(text.size());
        for (int i = 0; i < text.size(); ++i) anchors.append(srcStart + i);
    } else if (anchors.size() != text.size()) {
        // 防御：meta 中的显示文本长度可能与源码区间不一致（如 Caption 被外部改写）。
        // 宁可把多出的视图字符锚到区间末尾，也不能让 viewToSource 与 viewText 长度错位，
        // 否则文末光标映射会越界并触发 SourceMap 往返断言失败。
        const int fallback = anchors.last();
        const int oldSize = anchors.size();
        anchors.resize(text.size());
        for (int k = 0; k < anchors.size(); ++k) {
            if (anchors.at(k) < 0 || k >= oldSize) anchors[k] = fallback;
        }
    }

    const CharStyle activeStyle = ctx.styleStack.isEmpty()
                                      ? CharStyle() : ctx.styleStack.last();
    for (int k = 0; k < anchors.size(); ++k) {
        const int so = anchors.value(k);
        ctx.v2s.append(so);
        ctx.proj.charStyles.append(activeStyle);
        if (so >= 0 && so < ctx.s2v.size() && ctx.s2v[so] == -1) {
            ctx.s2v[so] = vs + k;
        }
    }
    ctx.charCursor += text.size();

    Anchor a;
    a.viewStart = vs;
    a.viewEnd = ctx.charCursor;
    a.kind = kind;
    a.type = type;
    ctx.proj.anchors.insert(nodeId, a);
}

void SourceMap::renderNode(const AstNode::Ptr& node, EmitContext& ctx) const {
    if (!node) return;
    const QString raw = m_source.mid(node->start, node->end - node->start);
    const NodeType t = node->type;

    switch (t) {
    case NodeType::Text: {
        QVector<int> cs;
        cs.reserve(node->end - node->start);
        for (int i = node->start; i < node->end; ++i) cs.append(i);
        emitText(ctx, raw, node->start, RenderKind::Text, node->id, t, cs);
        break;
    }
    case NodeType::Heading: {
        // 正常标题仍是单个可编辑文本；若标题参数里混入了图片/表格
        // （旧版插入逻辑可能造成），拆分渲染，避免整段 LaTeX 源码裸露。
        bool hasBlockChild = false;
        for (const auto& child : node->children) {
            if (child->type == NodeType::Table || child->type == NodeType::Image) {
                hasBlockChild = true;
                break;
            }
        }
        if (hasBlockChild) {
            // 误插入标题参数的图表：先显示标题文字（通常位于图表之后），
            // 再依次显示块对象，避免出现“图表在上、标题在下”的错位。
            QString headingText;
            QVector<int> headingMap;
            for (const auto& child : node->children) {
                if (child->type != NodeType::Text) continue;
                const QString part = m_source.mid(child->start, child->end - child->start);
                const QString trimmed = part.trimmed();
                if (trimmed.isEmpty()) continue;
                const int offset = part.indexOf(trimmed);
                if (!headingText.isEmpty()) headingText += QLatin1Char(' ');
                for (int i = 0; i < trimmed.size(); ++i) {
                    headingMap.append(child->start + offset + i);
                }
                headingText += trimmed;
            }
            if (!headingText.isEmpty()) {
                emitText(ctx, headingText, headingMap.value(0, node->start),
                         RenderKind::Text, node->id, t, headingMap);
            }
            for (const auto& child : node->children) {
                if (child->type != NodeType::Text) renderNode(child, ctx);
            }
            break;
        }
        const int b = raw.indexOf(QLatin1Char('{'));
        int csStart = node->start;
        QString content = raw;
        if (b >= 0) {
            csStart = node->start + b + 1;
            content = raw.mid(b + 1, raw.size() - b - 2);
        }
        QVector<int> cs;
        cs.reserve(content.size());
        for (int i = 0; i < content.size(); ++i) cs.append(csStart + i);
        emitText(ctx, content, csStart, RenderKind::Text, node->id, t, cs);
        break;
    }
    case NodeType::Emphasis: {
        const int b = raw.indexOf(QLatin1Char('{'));
        int csStart = node->start;
        QString content = raw;
        if (b >= 0) {
            csStart = node->start + b + 1;
            content = raw.mid(b + 1, raw.size() - b - 2);
        }
        QVector<int> cs;
        cs.reserve(content.size());
        for (int i = 0; i < content.size(); ++i) cs.append(csStart + i);
        emitText(ctx, content, csStart, RenderKind::Text, node->id, t, cs);
        break;
    }
    case NodeType::MathInline:
    case NodeType::MathDisplay: {
        QVector<int> cs;
        cs.reserve(node->end - node->start);
        for (int i = node->start; i < node->end; ++i) cs.append(i);
        emitText(ctx, raw, node->start, RenderKind::Text, node->id, t, cs);
        break;
    }
    case NodeType::Cite: {
        const QStringList keys = node->meta.value(QStringLiteral("keys")).toStringList();
        const QString label = QStringLiteral("[%1]").arg(keys.join(QLatin1Char(',')));
        // 占位：所有字符锚到节点起点
        emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
             QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Ref: {
        const QString key = node->meta.value(QStringLiteral("key")).toString();
        const QString label = QStringLiteral("[↪%1]").arg(key);
        emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
             QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Label: {
        const QString key = node->meta.value(QStringLiteral("key")).toString();
        const QString label = QStringLiteral("⟦%1⟧").arg(key);
        emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
             QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Comment: {
        const QString label = QStringLiteral("/*…*/");
        emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
             QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Caption: {
        // 只显示标题内容，命令外壳折叠（S1）
        const QString text = node->meta.value(QStringLiteral("text")).toString();
        const int b = raw.indexOf(QLatin1Char('{'));
        const int cs = b >= 0 ? node->start + b + 1 : node->start;
        QVector<int> csVec;
        csVec.reserve(text.size());
        for (int i = 0; i < text.size(); ++i) csVec.append(cs + i);
        emitText(ctx, text, cs, RenderKind::Text, node->id, t, csVec);
        break;
    }
    case NodeType::Item: {
        // 列表项标记：占位显示项目符号
        const QString label = QStringLiteral("• ");
        emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
             QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Styled: {
        // 行内字号/颜色：叠加样式栈后递归渲染子节点，源码仍逐字符锚定。
        CharStyle style = ctx.styleStack.isEmpty() ? CharStyle() : ctx.styleStack.last();
        const int sizePt = node->meta.value(QStringLiteral("sizePt"), 0).toInt();
        const QString color = node->meta.value(QStringLiteral("colorHex")).toString();
        if (sizePt > 0) style.sizePt = sizePt;
        if (!color.isEmpty()) style.colorHex = color;
        ctx.styleStack.append(style);
        for (const auto& c : node->children) renderNode(c, ctx);
        ctx.styleStack.removeLast();
        break;
    }
    case NodeType::Table: {
        const QString spec = node->meta.value(QStringLiteral("colspec")).toString();
        const QString label = QStringLiteral("▦ 表格(%1)").arg(spec);
        emitText(ctx, label, node->start, RenderKind::Opaque, node->id, t,
                 QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Image: {
        const QString path = node->meta.value(QStringLiteral("path")).toString();
        const int slash = qMax(path.lastIndexOf(QLatin1Char('/')),
                               path.lastIndexOf(QLatin1Char('\\')));
        const QString name = path.mid(slash + 1);
        const QString label = QStringLiteral("▧ 图片(%1)").arg(name);
        emitText(ctx, label, node->start, RenderKind::Opaque, node->id, t,
                 QVector<int>(label.size(), node->start));
        break;
    }
    case NodeType::Opaque: {
        const QString cmd = node->meta.value(QStringLiteral("cmd")).toString();
        // 写回式修订标记：只显示第二参数（修订文本），逐字符锚定到源码，
        // 插入蓝色、删除红色，避免把 \tsins{...}{...} 宏码裸露在类 Word 视图。
        if (cmd == RevisionCodec::insertCommand() ||
            cmd == RevisionCodec::deleteCommand()) {
            const QVector<RevisionMark> marks = RevisionCodec::parse(m_source);
            for (const RevisionMark& m : marks) {
                if (m.start != node->start) continue;
                CharStyle style;
                style.colorHex = (m.kind == RevisionMark::Kind::Insert)
                    ? QStringLiteral("#1A73E8") : QStringLiteral("#D93025");
                ctx.styleStack.append(style);
                QVector<int> cs;
                cs.reserve(m.textEnd - m.textStart);
                for (int i = m.textStart; i < m.textEnd; ++i) cs.append(i);
                emitText(ctx, m.text, m.textStart, RenderKind::Text, node->id, t, cs);
                ctx.styleStack.removeLast();
                break;
            }
            break;
        }
        if (isTechnicalCommand(cmd)) {
            // 导言区/纯排版命令不在类 Word 视图显示；不 emit 文本，
            // 其源码 offset 由 rebuild 的前向填充映射到最近可见位置。
            break;
        }
        // 已知的文本产出命令：显示排版后的字面文本，而不是 \TeX 源码碎片。
        static const QMap<QString, QString> kTextCommands = {
            {QStringLiteral("TeX"), QStringLiteral("TeX")},
            {QStringLiteral("LaTeX"), QStringLiteral("LaTeX")},
            {QStringLiteral("LaTeXe"), QStringLiteral("LaTeXe")},
            {QStringLiteral("textemdash"), QStringLiteral("—")},
            {QStringLiteral("textendash"), QStringLiteral("–")},
            {QStringLiteral("textellipsis"), QStringLiteral("…")},
            {QStringLiteral("copyright"), QStringLiteral("©")},
            {QStringLiteral("pounds"), QStringLiteral("£")}
        };
        if (kTextCommands.contains(cmd)) {
            const QString label = kTextCommands.value(cmd);
            emitText(ctx, label, node->start, RenderKind::Placeholder, node->id, t,
                     QVector<int>(label.size(), node->start));
            break;
        }
        // 关键：未知结构原样显示，逐字符锚定 → 无损往返
        QVector<int> cs;
        cs.reserve(node->end - node->start);
        for (int i = node->start; i < node->end; ++i) cs.append(i);
        emitText(ctx, raw, node->start, RenderKind::Opaque, node->id, t, cs);
        break;
    }
    case NodeType::Verbatim: {
        // 原样环境（tikzpicture 等）原样显示，逐字符锚定
        QVector<int> cs;
        cs.reserve(node->end - node->start);
        for (int i = node->start; i < node->end; ++i) cs.append(i);
        emitText(ctx, raw, node->start, RenderKind::Opaque, node->id, t, cs);
        break;
    }
    case NodeType::Environment: {
        const QString env = node->meta.value(QStringLiteral("env")).toString();
        const int viewStart = ctx.charCursor;
        // 所有环境外壳（\\begin/\\end）在类 Word 视图中都不显示，
        // 只呈现环境内容；源码仍完整保留，可在代码模式编辑。
        for (const auto& c : node->children) renderNode(c, ctx);
        // 记录覆盖范围，供可视化视图按环境设置段落对齐。
        if (env == QStringLiteral("center") || env == QStringLiteral("flushleft") ||
            env == QStringLiteral("flushright")) {
            Anchor a;
            a.viewStart = viewStart;
            a.viewEnd = ctx.charCursor;
            a.kind = RenderKind::Text;
            a.type = t;
            a.formattingOnly = true;  // 只标记对齐范围，内容由子节点负责渲染
            ctx.proj.anchors.insert(node->id, a);
        }
        break;
    }
    default: {
        QVector<int> cs;
        cs.reserve(node->end - node->start);
        for (int i = node->start; i < node->end; ++i) cs.append(i);
        emitText(ctx, raw, node->start, RenderKind::Opaque, node->id, t, cs);
        break;
    }
    }
}

Projection SourceMap::rebuild() {
    EmitContext ctx;
    ctx.source = &m_source;
    ctx.s2v = QVector<int>(m_source.size() + 1, -1);

    // 防御：DocumentModel 构造期间可能以空 AST 临时构造 SourceMap
    if (!m_ast) {
        ctx.s2v.fill(0);
        ctx.s2v[m_source.size()] = 0;
        ctx.proj.sourceToView = ctx.s2v;
        m_projection = ctx.proj;
        return m_projection;
    }

    // 导言区（\\documentclass … 到 \\begin{document} 之前）折叠为一个不显示的
    // 技术片段，避免整屏黄色宏包块。用不可见字符保留源码锚点，保证无损往返。
    const int docStart = preambleEnd();
    // 不渲染导言区节点；下方的前向填充会把这些源码 offset 映射到视图位置 0，
    // 既保证所有 offset 有映射，又不污染 viewText/viewToSource 的长度一致性。
    for (const auto& node : m_ast->children) {
        if (docStart > 0 && node->end <= docStart) continue;  // 跳过导言区
        renderNode(node, ctx);
    }

    ctx.proj.viewText = ctx.out.join(QString());
    ctx.proj.viewToSource = ctx.v2s;

    // 前向填充未可见源码 offset 到最近可见位置
    int last = 0;
    for (int j = 0; j < m_source.size(); ++j) {
        if (ctx.s2v[j] == -1) ctx.s2v[j] = last;
        else last = ctx.s2v[j];
    }
    ctx.s2v[m_source.size()] = ctx.proj.viewText.size();
    ctx.proj.sourceToView = ctx.s2v;

    m_projection = ctx.proj;
    return m_projection;
}

int SourceMap::sourceCursorToView(int sourceOffset) const {
    if (m_projection.sourceToView.isEmpty()) return 0;
    int off = qBound(0, sourceOffset, m_source.size());
    return m_projection.sourceToView.value(off, 0);
}

int SourceMap::viewCursorToSource(int viewPos) const {
    if (m_projection.viewToSource.isEmpty()) return m_source.size();
    int pos = qBound(0, viewPos, m_projection.viewToSource.size());
    if (pos == m_projection.viewToSource.size()) return m_source.size();
    return m_projection.viewToSource.value(pos, 0);
}

const AstNode* SourceMap::nodeAtSource(int offset) const {
    if (!m_ast) return nullptr;
    const AstNode* n = m_ast->deepestAt(offset);
    return (n == m_ast.data()) ? nullptr : n;
}

const AstNode* SourceMap::nodeById(const QString& nodeId) const {
    if (!m_ast || nodeId.isEmpty()) return nullptr;
    QVector<const AstNode*> pending;
    pending.append(m_ast.data());
    while (!pending.isEmpty()) {
        const AstNode* n = pending.takeLast();
        if (n->id == nodeId) return n;
        for (const AstNode::Ptr& child : n->children) pending.append(child.data());
    }
    return nullptr;
}

int SourceMap::preambleEnd() const {
    if (!m_ast) return 0;
    for (const auto& node : m_ast->children) {
        if (node && node->type == NodeType::Environment &&
            node->meta.value(QStringLiteral("env")).toString() == QStringLiteral("document")) {
            return node->start;
        }
    }
    return 0;
}

bool SourceMap::cursorRoundtripStable(int offset) const {
    const int srcSize = m_source.size();
    const int clamped = qBound(0, offset, srcSize);
    const int v = sourceCursorToView(clamped);
    const int back = viewCursorToSource(v);
    if (back == clamped) return true;

    // 导言区技术命令被折叠：其源码 offset 被前向填充到视图起点，
    // 不能要求“回到原 offset”；只要往返两端都落在导言区即视为稳定。
    const int pre = preambleEnd();
    // 导言区所有 offset 都折叠到视图起点；反查可能落到正文/结尾锚点，
    // 只要出发点是隐藏导言区且投影到视图 0，就视为同一隐藏区间的稳定往返。
    if (pre > 0 && clamped < pre && (back <= pre || v == 0)) return true;

    // 占位节点（引用/交叉引用/图片等）多个视图字符锚到同一源码起点：
    // 放宽为同一 AST 节点内的往返稳定，避免正常编辑被事务回滚误伤。
    const AstNode* a = nodeAtSource(clamped);
    const AstNode* b = nodeAtSource(back);
    if (a && a == b) return true;

    return false;
}

} // namespace paper
