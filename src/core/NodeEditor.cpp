#include "NodeEditor.h"

#include <QChar>
#include <QMetaType>
#include <algorithm>

namespace paper {

QStringList NodeEditor::headingCommands() {
    return {QStringLiteral("chapter"), QStringLiteral("section"),
            QStringLiteral("subsection"), QStringLiteral("subsubsection"),
            QStringLiteral("paragraph"), QStringLiteral("subparagraph")};
}

QStringList NodeEditor::emphasisCommands() {
    return {QStringLiteral("textbf"), QStringLiteral("emph"),
            QStringLiteral("textit"), QStringLiteral("texttt"),
            QStringLiteral("underline"), QStringLiteral("mathrm")};
}

QStringList NodeEditor::environmentNames() {
    return {QStringLiteral("itemize"), QStringLiteral("enumerate"),
            QStringLiteral("description"), QStringLiteral("center"),
            QStringLiteral("flushleft"), QStringLiteral("flushright"),
            QStringLiteral("quote"), QStringLiteral("quotation"),
            QStringLiteral("abstract"), QStringLiteral("figure"),
            QStringLiteral("table"), QStringLiteral("equation"),
            QStringLiteral("align"), QStringLiteral("align*"),
            QStringLiteral("gather"), QStringLiteral("matrix"),
            QStringLiteral("pmatrix"), QStringLiteral("tabular"), QStringLiteral("verbatim"),
            QStringLiteral("tikzpicture"), QStringLiteral("lstlisting"),
            QStringLiteral("minted")};
}

QString NodeEditor::commandForLevel(int level) {
    const QStringList cmds = headingCommands();
    const int idx = qBound(1, level, cmds.size()) - 1;
    return cmds.value(idx, QStringLiteral("section"));
}

int NodeEditor::levelForCommand(const QString& cmd) {
    const int idx = headingCommands().indexOf(cmd);
    return idx < 0 ? 2 : idx + 1;
}

NodeCapability NodeEditor::capability(const AstNode* node, const QString& source) {
    NodeCapability c;
    if (!node) {
        c.reason = QStringLiteral("没有选中节点");
        return c;
    }
    c.nodeType = nodeTypeName(node->type);
    const int len = node->end - node->start;
    if (len <= 0 || node->start < 0 || node->end > source.size()) {
        c.reason = QStringLiteral("节点源码区间无效");
        return c;
    }
    const QString raw = source.mid(node->start, len);

    auto withBraces = [&](const char* what) -> bool {
        const int b = raw.indexOf(QLatin1Char('{'));
        if (b < 0 || node->end - 1 <= node->start + b) {
            c.reason = QStringLiteral("%1 参数不完整").arg(QString::fromUtf8(what));
            return false;
        }
        c.textStart = node->start + b + 1;
        c.textEnd = node->end - 1;
        c.text = source.mid(c.textStart, c.textEnd - c.textStart);
        return true;
    };

    switch (node->type) {
    case NodeType::Text:
        c.kind = NodeEditKind::Text;
        c.textEditable = true;
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("text")};
        c.textStart = node->start;
        c.textEnd = node->end;
        c.text = raw;
        break;

    case NodeType::Heading:
        c.kind = NodeEditKind::Heading;
        c.cmd = node->meta.value(QStringLiteral("cmd")).toString();
        c.level = levelForCommand(c.cmd);
        c.properties = {QStringLiteral("text"), QStringLiteral("level")};
        if (withBraces("标题")) {
            c.textEditable = true;
            c.propertiesEditable = true;
        }
        break;

    case NodeType::Emphasis:
        c.kind = NodeEditKind::Emphasis;
        c.cmd = node->meta.value(QStringLiteral("cmd")).toString();
        c.properties = {QStringLiteral("text"), QStringLiteral("cmd")};
        if (withBraces("强调命令")) {
            c.textEditable = true;
            c.propertiesEditable = true;
        }
        break;

    case NodeType::Caption:
        c.kind = NodeEditKind::Caption;
        c.properties = {QStringLiteral("text")};
        if (withBraces("caption")) {
            c.textEditable = true;
            c.propertiesEditable = true;
        }
        break;

    case NodeType::MathInline:
    case NodeType::MathDisplay: {
        c.kind = NodeEditKind::Math;
        c.properties = {QStringLiteral("text")};
        const bool display = raw.startsWith(QStringLiteral("\\["));
        const int open = display ? 2 : 1;
        const int close = display ? 2 : 1;
        if (raw.size() > open + close) {
            c.textStart = node->start + open;
            c.textEnd = node->end - close;
            c.text = source.mid(c.textStart, c.textEnd - c.textStart);
            c.textEditable = true;
            c.propertiesEditable = true;
        } else {
            c.reason = QStringLiteral("公式内容为空");
        }
        break;
    }

    case NodeType::Environment:
        c.kind = NodeEditKind::Structural;
        c.env = node->meta.value(QStringLiteral("env")).toString();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("env")};
        c.reason = QStringLiteral("环境内容由子节点承载；可改名或在节点后插入新节点");
        break;

    case NodeType::Cite:
        c.kind = NodeEditKind::Placeholder;
        c.keys = node->meta.value(QStringLiteral("keys")).toStringList();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("keys")};
        c.reason = QStringLiteral("引用占位节点：文本不可直接编辑，可修改 citation keys");
        break;

    case NodeType::Ref:
    case NodeType::Label:
        c.kind = NodeEditKind::Placeholder;
        c.key = node->meta.value(QStringLiteral("key")).toString();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("key")};
        c.reason = QStringLiteral("标签占位节点：文本不可直接编辑，可修改 key");
        break;

    case NodeType::Item:
        c.kind = NodeEditKind::Placeholder;
        c.label = node->meta.value(QStringLiteral("label")).toString();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("label")};
        c.reason = QStringLiteral("列表项标记：文本不可直接编辑，可修改可选标签");
        break;

    case NodeType::Table:
        c.kind = NodeEditKind::Placeholder;
        c.env = node->meta.value(QStringLiteral("env")).toString();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("envSpec")};
        c.reason = QStringLiteral("表格对象：双击可修改列格式；单元格内容请在代码模式编辑");
        break;

    case NodeType::Image:
        c.kind = NodeEditKind::Placeholder;
        c.path = node->meta.value(QStringLiteral("path")).toString();
        c.width = node->meta.value(QStringLiteral("width")).toString();
        c.propertiesEditable = true;
        c.properties = {QStringLiteral("path"), QStringLiteral("width")};
        c.reason = QStringLiteral("图片对象：双击可修改路径与显示宽度");
        break;

    case NodeType::Styled:
        c.kind = NodeEditKind::Emphasis;
        c.reason = QStringLiteral("字号/颜色由格式工具栏管理；也可在代码模式直接编辑");
        break;

    case NodeType::Opaque:
    case NodeType::Verbatim:
    case NodeType::Comment:
        c.kind = NodeEditKind::Opaque;
        c.rawEditable = true;
        c.rawText = raw;
        c.rawStart = node->start;
        c.rawEnd = node->end;
        c.reason = QStringLiteral("原样片段：双击可编辑原始 LaTeX，按原文逐字节回写（单步可撤销）");
        break;

    case NodeType::Document:
    default:
        c.kind = NodeEditKind::Opaque;
        c.reason = QStringLiteral("文档外壳：为保证无损往返，请在源码视图编辑");
        break;
    }
    return c;
}

namespace {

/** 原始 LaTeX 的轻量安全检查：忽略转义符与行注释后，大括号必须成对。 */
bool rawBracesBalanced(const QString& text) {
    int depth = 0;
    bool escaped = false;
    bool inComment = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (inComment) {
            if (ch == QLatin1Char('\n')) inComment = false;
            continue;
        }
        if (escaped) {
            escaped = false;
            continue;
        }
        if (ch == QLatin1Char('\\')) {
            escaped = true;
            continue;
        }
        if (ch == QLatin1Char('%')) {
            inComment = true;
            continue;
        }
        if (ch == QLatin1Char('{')) {
            ++depth;
        } else if (ch == QLatin1Char('}')) {
            --depth;
            if (depth < 0) return false;
        }
    }
    return !escaped && depth == 0;
}

} // namespace

NodeEdit NodeEditor::replaceText(const QString& source, const AstNode* node,
                                 const QString& newText) {
    Q_UNUSED(source);
    NodeEdit e;
    e.targetNodeId = node ? node->id : QString();
    e.label = QStringLiteral("visual-edit-text");
    const NodeCapability c = capability(node, source);
    if (!c.textEditable) {
        e.error = c.reason.isEmpty() ? QStringLiteral("该节点不支持文本编辑") : c.reason;
        return e;
    }

    // 受控转义：未转义的 } 必须写成 \}，否则会提前闭合命令参数。
    QString escaped;
    bool afterBackslash = false;
    for (int i = 0; i < newText.size(); ++i) {
        const QChar ch = newText.at(i);
        if (afterBackslash) {
            escaped.append(ch);
            afterBackslash = false;
            continue;
        }
        if (ch == QLatin1Char('\\')) {
            escaped.append(ch);
            afterBackslash = true;
            continue;
        }
        if (ch == QLatin1Char('}')) {
            escaped.append(QStringLiteral("\\}"));
            continue;
        }
        escaped.append(ch);
    }

    e.ok = true;
    e.pos = c.textStart;
    e.removed = c.textEnd - c.textStart;
    e.inserted = escaped;
    e.cursorAfter = e.pos + escaped.size();
    return e;
}

NodeEdit NodeEditor::replaceRaw(const QString& source, const AstNode* node,
                                const QString& newRaw) {
    NodeEdit e;
    e.targetNodeId = node ? node->id : QString();
    e.label = QStringLiteral("visual-edit-raw");
    const NodeCapability c = capability(node, source);
    if (!c.rawEditable) {
        e.error = c.reason.isEmpty() ? QStringLiteral("该节点不支持原始 LaTeX 编辑") : c.reason;
        return e;
    }
    if (newRaw.isEmpty()) {
        e.error = QStringLiteral("原始 LaTeX 片段不能为空；如需删除请使用代码模式。");
        return e;
    }
    if (newRaw.size() > 65536) {
        e.error = QStringLiteral("片段超过 64K 字符，请在代码模式编辑。");
        return e;
    }
    if (newRaw.contains(QStringLiteral("\\begin{document}")) ||
        newRaw.contains(QStringLiteral("\\end{document}"))) {
        e.error = QStringLiteral("不能在片段中插入 document 环境，以免破坏文档外壳。");
        return e;
    }
    // Verbatim/注释按原文逐字节保留，不做 LaTeX 语法假设。
    if (node->type != NodeType::Verbatim && node->type != NodeType::Comment &&
        !rawBracesBalanced(newRaw)) {
        e.error = QStringLiteral("大括号不匹配，已阻止提交；请检查 \\{ 与 \\} 是否成对。");
        return e;
    }

    e.ok = true;
    e.pos = c.rawStart;
    e.removed = c.rawEnd - c.rawStart;
    e.inserted = newRaw;
    e.cursorAfter = e.pos + newRaw.size();
    return e;
}

NodeEdit NodeEditor::removeNode(const QString& source, const AstNode* node) {
    NodeEdit e;
    e.targetNodeId = node ? node->id : QString();
    e.label = QStringLiteral("visual-remove-cite");
    if (!node || node->type != NodeType::Cite) {
        e.error = QStringLiteral("只有引用节点可以通过此入口删除；其他节点请在代码模式处理。");
        return e;
    }
    const QString raw = source.mid(node->start, node->end - node->start);
    if (!raw.contains(QLatin1Char('{')) || !raw.contains(QLatin1Char('}')) ||
        !rawBracesBalanced(raw)) {
        e.error = QStringLiteral("引用片段花括号不完整，已阻止删除；请在代码模式检查。");
        return e;
    }
    e.ok = true;
    e.pos = node->start;
    e.removed = node->end - node->start;
    e.inserted.clear();
    e.cursorAfter = e.pos;
    return e;
}

QVector<NodeEdit> NodeEditor::setProperty(const QString& source, const AstNode* node,
                                          const QString& name, const QVariant& value) {
    QVector<NodeEdit> result;
    if (!node) return result;
    const NodeCapability c = capability(node, source);

    if (name == QStringLiteral("text")) {
        result.append(replaceText(source, node, value.toString()));
        return result;
    }
    if (!c.propertiesEditable || !c.properties.contains(name)) {
        NodeEdit e;
        e.ok = false;
        e.targetNodeId = node->id;
        e.error = QStringLiteral("该节点不支持属性 %1").arg(name);
        result.append(e);
        return result;
    }

    auto makeEdit = [&](int pos, int removed, const QString& inserted,
                        const QString& label) {
        NodeEdit e;
        e.ok = true;
        e.pos = pos;
        e.removed = removed;
        e.inserted = inserted;
        e.label = label;
        e.cursorAfter = pos + inserted.size();
        e.targetNodeId = node->id;
        return e;
    };

    if (name == QStringLiteral("level")) {
        const QString cmd = value.typeId() == QMetaType::Int
                                ? commandForLevel(value.toInt())
                                : value.toString();
        if (!headingCommands().contains(cmd) || cmd == c.cmd) return result;
        result.append(makeEdit(node->start + 1, c.cmd.size(), cmd,
                               QStringLiteral("visual-set-level")));
        return result;
    }

    if (name == QStringLiteral("cmd")) {
        const QString cmd = value.toString();
        if (!emphasisCommands().contains(cmd) || cmd == c.cmd) return result;
        result.append(makeEdit(node->start + 1, c.cmd.size(), cmd,
                               QStringLiteral("visual-set-style")));
        return result;
    }

    if (name == QStringLiteral("env")) {
        const QString env = value.toString();
        if (!environmentNames().contains(env) || env == c.env) return result;
        const int beginPos = node->start + QStringLiteral("\\begin{").size();
        result.append(makeEdit(beginPos, c.env.size(), env,
                               QStringLiteral("visual-set-env")));

        const QString endTag = QStringLiteral("\\end{") + c.env + QStringLiteral("}");
        const int idx = source.lastIndexOf(endTag, node->end - 1);
        if (idx >= node->start) {
            const int endPos = idx + QStringLiteral("\\end{").size();
            result.append(makeEdit(endPos, c.env.size(), env,
                                   QStringLiteral("visual-set-env-end")));
        }
        return result;
    }

    if (name == QStringLiteral("keys")) {
        QStringList keys = value.typeId() == QMetaType::QStringList
                               ? value.toStringList()
                               : value.toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (QString& k : keys) k = k.trimmed();
        keys.removeAll(QString());
        if (keys.isEmpty()) {
            NodeEdit e;
            e.ok = false;
            e.targetNodeId = node->id;
            e.error = QStringLiteral("Citation keys 不能为空；如需删除引用请使用「删除引用」按钮或代码模式。");
            result.append(e);
            return result;
        }
        const QString raw = source.mid(node->start, node->end - node->start);
        const int b = raw.indexOf(QLatin1Char('{'));
        const int e = raw.lastIndexOf(QLatin1Char('}'));
        if (b < 0 || e <= b) return result;
        const QString joined = keys.join(QStringLiteral(","));
        if (keys == c.keys) return result;
        result.append(makeEdit(node->start + b + 1, e - b - 1, joined,
                               QStringLiteral("visual-set-keys")));
        return result;
    }

    if (name == QStringLiteral("key")) {
        const QString key = value.toString().trimmed();
        if (key == c.key) return result;
        const QString raw = source.mid(node->start, node->end - node->start);
        const int b = raw.indexOf(QLatin1Char('{'));
        const int e = raw.lastIndexOf(QLatin1Char('}'));
        if (b < 0 || e <= b) return result;
        result.append(makeEdit(node->start + b + 1, e - b - 1, key,
                               QStringLiteral("visual-set-key")));
        return result;
    }

    if (name == QStringLiteral("label")) {
        const QString label = value.toString().trimmed();
        if (label == c.label) return result;
        const int after = node->start + QStringLiteral("\\item").size();
        const int b = node->end;  // parser 把 node.end 设为可选参数之后的边界
        if (b > after) {
            // 已有 [label]：整段替换或移除
            const QString inserted = label.isEmpty()
                                         ? QString()
                                         : QStringLiteral("[") + label + QStringLiteral("]");
            result.append(makeEdit(after, b - after, inserted,
                                   QStringLiteral("visual-set-item-label")));
        } else if (!label.isEmpty()) {
            // 无可选参数：插入 [label]
            result.append(makeEdit(after, 0,
                                   QStringLiteral("[") + label + QStringLiteral("]"),
                                   QStringLiteral("visual-set-item-label")));
        }
        return result;
    }

    const QString nodeRaw = source.mid(node->start, node->end - node->start);
    if (name == QStringLiteral("envSpec")) {
        const QString tag = QStringLiteral("\\begin{tabular}");
        const int brace = nodeRaw.indexOf(QLatin1Char('{'), tag.size());
        const int close = nodeRaw.lastIndexOf(QLatin1Char('}'));
        if (brace < 0 || close <= brace) return result;
        const QString spec = value.toString().trimmed();
        if (spec.isEmpty() || spec == nodeRaw.mid(brace + 1, close - brace - 1)) return result;
        result.append(makeEdit(node->start + brace + 1, close - brace - 1, spec,
                               QStringLiteral("visual-set-tabular-spec")));
        return result;
    }

    if (name == QStringLiteral("path")) {
        const int brace = nodeRaw.lastIndexOf(QLatin1Char('{'));
        const int close = nodeRaw.lastIndexOf(QLatin1Char('}'));
        if (brace < 0 || close <= brace) return result;
        const QString path = value.toString().trimmed();
        if (path.isEmpty() || path == nodeRaw.mid(brace + 1, close - brace - 1)) return result;
        result.append(makeEdit(node->start + brace + 1, close - brace - 1, path,
                               QStringLiteral("visual-set-image-path")));
        return result;
    }

    if (name == QStringLiteral("width")) {
        const QString width = value.toString().trimmed();
        if (width.isEmpty()) return result;
        const int optStart = nodeRaw.indexOf(QStringLiteral("[width="));
        if (optStart >= 0) {
            const int optEnd = nodeRaw.indexOf(QLatin1Char(']'), optStart);
            if (optEnd > optStart) {
                const int from = optStart + QStringLiteral("[width=").size();
                if (nodeRaw.mid(from, optEnd - from) != width) {
                    result.append(makeEdit(node->start + from, optEnd - from, width,
                                           QStringLiteral("visual-set-image-width")));
                }
            }
            return result;
        }
        const int cmdEnd = nodeRaw.indexOf(QLatin1Char('{'));
        if (cmdEnd < 0) return result;
        result.append(makeEdit(node->start + cmdEnd, 0,
                               QStringLiteral("[width=") + width + QStringLiteral("]"),
                               QStringLiteral("visual-set-image-width")));
        return result;
    }

    return result;
}

NodeEdit NodeEditor::insertAfter(const QString& source, const AstNode* node,
                                 const QString& snippet, const QString& label) {
    NodeEdit e;
    e.targetNodeId = node ? node->id : QString();
    e.label = label.isEmpty() ? QStringLiteral("visual-insert") : label;
    if (!node || snippet.isEmpty()) {
        e.error = QStringLiteral("节点或插入内容为空");
        return e;
    }
    e.ok = true;
    e.pos = qBound(0, node->end, source.size());
    e.removed = 0;
    e.inserted = snippet;
    e.cursorAfter = e.pos + snippet.size();
    return e;
}

QString NodeEditor::applyEdits(const QString& source, const QVector<NodeEdit>& edits,
                               int* firstCursor) {
    QVector<NodeEdit> valid;
    for (const NodeEdit& e : edits) {
        if (e.ok) valid.append(e);
    }

    // 先按位置升序挑选互不重叠的指令（靠前的优先），再降序应用。
    std::sort(valid.begin(), valid.end(), [](const NodeEdit& a, const NodeEdit& b) {
        if (a.pos != b.pos) return a.pos < b.pos;
        return a.removed > b.removed;
    });
    QVector<NodeEdit> accepted;
    int lastEnd = -1;
    for (const NodeEdit& e : valid) {
        if (e.pos < lastEnd) continue;
        accepted.append(e);
        lastEnd = e.pos + e.removed;
    }
    std::sort(accepted.begin(), accepted.end(), [](const NodeEdit& a, const NodeEdit& b) {
        if (a.pos != b.pos) return a.pos > b.pos;
        return a.removed > b.removed;
    });

    QString out = source;
    int lastStart = source.size() + 1;
    int cursor = -1;
    for (const NodeEdit& e : accepted) {
        const int pos = qBound(0, e.pos, out.size());
        const int removed = qBound(0, e.removed, out.size() - pos);
        if (pos + removed > lastStart) continue;  // 重叠指令跳过，保持源码安全
        out.replace(pos, removed, e.inserted);
        lastStart = pos;
        cursor = e.cursorAfter;
    }
    if (firstCursor) *firstCursor = cursor;
    return out;
}

QString NodeEditor::describeNode(const AstNode* node) {
    if (!node) return QStringLiteral("未选中节点");
    return QStringLiteral("%1 · %2 · 源码 %3–%4")
        .arg(nodeTypeName(node->type), node->id)
        .arg(node->start)
        .arg(node->end);
}

} // namespace paper
