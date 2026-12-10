#include "VisualEditor.h"
#include "ui/Theme.h"
#include "AstNode.h"
#include "DocumentModel.h"
#include "FormatCommands.h"
#include "SpellCheckService.h"
#include "LatexFragmentObject.h"
#include "NodeEditor.h"
#include "SourceMap.h"

#include <QAction>
#include <QActionGroup>
#include <QDir>
#include <QFontMetricsF>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFont>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QToolTip>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextFormat>
#include <QTextDocument>
#include <algorithm>

namespace paper {

namespace {

/** 按语义类型返回标题层级（0 表示非标题）。 */
int headingLevel(NodeType t, const AstNode* node) {
    if (t != NodeType::Heading || !node) return 0;
    return node->meta.value(QStringLiteral("level")).toInt();
}

/**
 * 投影文本是「占位符展开前」的表示（引用为 [key]、opaque 为原始片段），
 * 而 QTextDocument 中每个受保护锚点只有一个 U+FFFC。做增量对比前必须
 * 把投影折叠成与 toPlainText() 完全一致的形式，否则任何打字都会错位回退。
 */
QString projectionAsDocumentText(const Projection& p) {
    struct Range { int start; int end; RenderKind kind; };
    QVector<Range> ranges;
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (a.formattingOnly) continue;
        if (a.viewEnd > a.viewStart) ranges.append({a.viewStart, a.viewEnd, a.kind});
    }
    std::sort(ranges.begin(), ranges.end(),
              [](const Range& a, const Range& b) { return a.start < b.start; });

    QString out;
    int pos = 0;
    for (const Range& r : ranges) {
        if (r.start > pos) out.append(p.viewText.mid(pos, r.start - pos));
        if (r.kind == RenderKind::Text) {
            out.append(p.viewText.mid(r.start, r.end - r.start));
        } else {
            out.append(QChar::ObjectReplacementCharacter);
        }
        pos = r.end;
    }
    if (pos < p.viewText.size()) out.append(p.viewText.mid(pos));
    return out;
}

} // namespace

VisualEditor::VisualEditor(QWidget* parent)
    : QTextEdit(parent) {
    m_fragmentObject = new LatexFragmentObject(this);
    document()->documentLayout()->registerHandler(
        LatexFragmentObject::ObjectType, m_fragmentObject);
    // 类 Word 阅读基线：正文 11pt + 跨端中文字体栈（代码模式仍为 10pt 等宽）
    QFont bodyFont;
    bodyFont.setFamilies(theme::UiFonts);
    bodyFont.setPointSize(11);
    document()->setDefaultFont(bodyFont);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    viewport()->installEventFilter(this);
    setUndoRedoEnabled(false);  // 撤销统一由 DocumentModel 命令栈管理

    connect(document(), &QTextDocument::contentsChanged,
            this, [this]() { onContentsChanged(0, 0, 0); });
}

VisualEditor::~VisualEditor() = default;

void VisualEditor::setModel(DocumentModel* model) {
    m_model = model;
    renderProjection();
}

void VisualEditor::renderProjection() {
    renderProjection(-1);
}

namespace {

const AstNode* firstHeadingWithBlocks(const AstNode* node) {
    if (!node) return nullptr;
    if (node->type == NodeType::Heading) {
        for (const auto& child : node->children) {
            if (child->type == NodeType::Table || child->type == NodeType::Image) return node;
        }
    }
    for (const auto& child : node->children) {
        if (const AstNode* hit = firstHeadingWithBlocks(child.data())) return hit;
    }
    return nullptr;
}

QString headingTitle(const AstNode* heading, const QString& source) {
    QString title;
    for (const auto& child : heading->children) {
        if (child->type != NodeType::Text) continue;
        const QString part = source.mid(child->start, child->end - child->start).trimmed();
        if (part.isEmpty()) continue;
        if (!title.isEmpty()) title += QLatin1Char(' ');
        title += part;
    }
    return title;
}

} // namespace

bool VisualEditor::repairMisplacedHeadingBlocks() {
    if (!m_model || m_repairing) return false;
    const AstNode* heading = firstHeadingWithBlocks(m_model->ast().data());
    if (!heading) return false;

    const QString source = m_model->source();
    const int brace = source.indexOf(QLatin1Char('{'), heading->start);
    if (brace < 0 || brace >= heading->end) return false;

    QString replacement = source.mid(heading->start, brace + 1 - heading->start);
    replacement += headingTitle(heading, source);
    replacement += QLatin1Char('}');
    for (const auto& child : heading->children) {
        if (child->type != NodeType::Table && child->type != NodeType::Image) continue;
        replacement += QStringLiteral("\n\n");
        replacement += source.mid(child->start, child->end - child->start).trimmed();
    }
    replacement += QStringLiteral("\n");

    m_repairing = true;
    m_applying = true;
    m_model->applyEdit(heading->start, heading->end - heading->start, replacement,
                       QStringLiteral("repair-heading-blocks"));
    m_applying = false;
    m_repairing = false;
    emit messageRequested(QStringLiteral("已自动修复图表误插入标题的结构"));
    return true;
}

void VisualEditor::renderProjection(int projPosHint) {
    if (!m_model) return;
    if (!m_rendering && !m_applying && repairMisplacedHeadingBlocks()) {
        projPosHint = -1;
    }

    // 渲染前记录要保留的投影位置与滚动状态（renderProjection 会清空并重建文档）
    int projHint = projPosHint;
    if (projHint < 0) {
        const int oldView = textCursor().position();
        projHint = m_viewToProj.value(oldView, m_viewToProj.value(qMax(0, oldView - 1), 0));
    }
    const int vScroll = verticalScrollBar()->value();
    const int hScroll = horizontalScrollBar()->value();
    const QTextCursor oldCursor = textCursor();
    const int selLen = qMax(0, oldCursor.selectionEnd() - oldCursor.selectionStart());

    m_rendering = true;

    const Projection p = m_model->project();
    QTextCursor cursor(document());
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    cursor.movePosition(QTextCursor::Start);

    m_viewToProj.clear();
    m_projToView = QVector<int>(p.viewText.size(), -1);

    struct Point { int start; QString id; RenderKind kind; NodeType type; };
    QVector<Point> points;
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (!a.formattingOnly && a.viewEnd > a.viewStart) {
            points.append({a.viewStart, it.key(), a.kind, a.type});
        }
    }
    std::sort(points.begin(), points.end(),
              [](const Point& a, const Point& b) { return a.start < b.start; });

    QFont baseFont = document()->defaultFont();
    auto textFormat = [&](NodeType type, const QString& id, int projPos = -1) -> QTextCharFormat {
        QTextCharFormat f;
        f.setForeground(QColor(theme::tokenColor("textPrimary")));
        const AstNode* node = m_model->sourceMap().nodeById(id);
        switch (type) {
        case NodeType::Heading: {
            const int lvl = headingLevel(type, node);
            f.setFontWeight(QFont::Bold);
            f.setFontPointSize(baseFont.pointSizeF() + 6 - qMin(5, lvl));
            f.setForeground(QColor(theme::tokenColor("textStrong")));
            break;
        }
        case NodeType::Emphasis:
            f.setFontWeight(QFont::DemiBold);
            f.setForeground(QColor(theme::tokenColor("accentText")));
            if (node &&
                node->meta.value(QStringLiteral("cmd")).toString() == QStringLiteral("underline")) {
                f.setFontUnderline(true);
            }
            break;
        case NodeType::MathInline:
        case NodeType::MathDisplay:
            f.setFontFamilies(theme::MonoFonts);
            f.setBackground(QColor(theme::tokenColor("mathSoft")));
            f.setForeground(QColor(theme::tokenColor("mathText")));
            break;
        case NodeType::Caption:
            f.setFontItalic(true);
            f.setForeground(QColor(theme::tokenColor("textSecondary")));
            break;
        case NodeType::Text:
            break;
        default:
            break;
        }
        if (projPos >= 0 && projPos < p.charStyles.size()) {
            const CharStyle style = p.charStyles.at(projPos);
            if (style.sizePt > 0) f.setFontPointSize(style.sizePt);
            if (!style.colorHex.isEmpty()) {
                QColor color(style.colorHex);
                if (!color.isValid() && style.colorHex.size() == 6) {
                    color = QColor(QLatin1Char('#') + style.colorHex);
                }
                if (color.isValid()) f.setForeground(color);
            }
        }
        return f;
    };

    auto insertPlain = [&](const QString& text, int projStart, NodeType type,
                           const QString& id) {
        for (int i = 0; i < text.size(); ++i) {
            const int projPos = projStart + i;
            const int viewPos = cursor.position();
            m_viewToProj.insert(viewPos, projPos);
            if (projPos >= 0 && projPos < m_projToView.size()) {
                m_projToView[projPos] = viewPos;
            }
            cursor.insertText(QString(text.at(i)),
                              textFormat(type, id, projPos));
        }
    };

    int pos = 0;
    for (const Point& point : points) {
        if (point.start > pos) {
            insertPlain(p.viewText.mid(pos, point.start - pos), pos,
                        NodeType::Text, QString());
        }
        const Anchor a = p.anchors.value(point.id);
        const int viewPos = cursor.position();

        if (a.kind == RenderKind::Text) {
            // 可原位直接编辑：按语义类型设置字体，不包裹对象。
            const QTextCharFormat fmt = textFormat(a.type, point.id, a.viewStart);
            for (int q = a.viewStart; q < a.viewEnd && q < m_projToView.size(); ++q) {
                m_viewToProj.insert(viewPos + (q - a.viewStart), q);
                m_projToView[q] = viewPos + (q - a.viewStart);
            }
            cursor.insertText(p.viewText.mid(a.viewStart, a.viewEnd - a.viewStart), fmt);
        } else {
            // 受保护片段：引用/标签/注释/公式占位/opaque 折叠为对象。
            m_viewToProj.insert(viewPos, a.viewStart);
            for (int q = a.viewStart; q < a.viewEnd && q < m_projToView.size(); ++q) {
                m_projToView[q] = viewPos;
            }
            QString kind = a.kind == RenderKind::Opaque
                               ? QStringLiteral("opaque")
                               : QStringLiteral("placeholder");
            if (a.type == NodeType::Table) kind = QStringLiteral("table");
            else if (a.type == NodeType::Image) kind = QStringLiteral("image");

            QString objectSource = p.viewText.mid(a.viewStart, a.viewEnd - a.viewStart);
            const AstNode* node = m_model->sourceMap().nodeById(point.id);
            if (a.type == NodeType::Table || a.type == NodeType::Image) {
                if (node) {
                    objectSource = m_model->source().mid(node->start, node->end - node->start);
                }
            }

            // 引用按当前文献格式显示（[1] / (作者, 年份)），不要暴露 cite key 芯片。
            QString objectDisplay = objectSource;
            if (a.type == NodeType::Cite) {
                kind = QStringLiteral("citation");
                QStringList keys = node ? node->meta.value(QStringLiteral("keys")).toStringList()
                                        : QStringList();
                if (keys.isEmpty() && objectSource.size() > 2) {
                    keys = objectSource.mid(1, objectSource.size() - 2)
                               .split(QLatin1Char(','), Qt::SkipEmptyParts);
                }
                objectDisplay = m_citationLabels.value(keys.join(QLatin1Char(',')), objectSource);
            } else if ((kind == QStringLiteral("opaque") || kind == QStringLiteral("placeholder")) &&
                       !objectSource.contains(QLatin1Char('\\')) &&
                       !objectSource.contains(QLatin1Char('{')) &&
                       !objectSource.contains(QLatin1Char('[')) &&
                       !objectSource.contains(QChar(0x21AA))) {
                // \TeX / \LaTeX 等已知文本命令的呈现文本：纯文本，不套源码芯片。
                kind = QStringLiteral("inline-text");
            }

            const bool blockObject = a.type == NodeType::Table || a.type == NodeType::Image;
            if (blockObject && cursor.position() > 0) {
                const QChar previous = document()->characterAt(cursor.position() - 1);
                if (previous != QChar::ParagraphSeparator && previous != QLatin1Char('\n')) {
                    m_viewToProj.insert(cursor.position(), a.viewStart);
                    cursor.insertBlock();
                }
            }

            QTextCharFormat objFmt;
            objFmt.setObjectType(LatexFragmentObject::ObjectType);
            objFmt.setProperty(LatexFragmentObject::PropSource, objectSource);
            objFmt.setProperty(LatexFragmentObject::PropKind, kind);
            objFmt.setProperty(LatexFragmentObject::PropDisplay, objectDisplay);
            objFmt.setProperty(LatexFragmentObject::PropNodeId, point.id);
            objFmt.setProperty(LatexFragmentObject::PropBaseDir, m_resourceDirectory);
            cursor.insertText(QString(QChar::ObjectReplacementCharacter), objFmt);

            // 表格/图片是块级对象：即使源码里紧贴下一段文字，也强制另起一段，
            // 否则对象会与正文挤在同一行，视觉上仍像源码片段。
            if (blockObject &&
                (a.viewEnd >= p.viewText.size() ||
                 p.viewText.at(a.viewEnd) != QLatin1Char('\n'))) {
                m_viewToProj.insert(cursor.position(),
                                    qMax(a.viewStart, a.viewEnd - 1));
                cursor.insertBlock();
            }
        }
        pos = a.viewEnd;
    }
    if (pos < p.viewText.size()) {
        insertPlain(p.viewText.mid(pos), pos, NodeType::Text, QString());
    }

    // 类 Word 排版：行高 1.6× + 段后 4px（只改段落格式，不动文本与 offset 映射）
    const QFontMetricsF bodyMetrics(baseFont);
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        QTextCursor bc(b);
        QTextBlockFormat bf = bc.blockFormat();
        // 对象块的高度已经是图片/表格的真实高度，再乘 1.6 行距会在
        // 对象下方留出半屏空白（对象块 380px 会前进 608px）。
        const bool objectBlock = b.text().contains(QChar::ObjectReplacementCharacter);
        if (objectBlock) {
            bf.setLineHeight(0, QTextBlockFormat::SingleHeight);
        } else {
            bf.setLineHeight(qRound(m_lineHeight * 100), QTextBlockFormat::ProportionalHeight);
        }
        bf.setBottomMargin(m_paragraphBottomPx);

        QString nodeId = nodeIdAtViewPos(b.position());
        const AstNode* node = m_model->sourceMap().nodeById(nodeId);
        const bool structural = node &&
            (node->type == NodeType::Heading || node->type == NodeType::Caption ||
             node->type == NodeType::Item || node->type == NodeType::Table ||
             node->type == NodeType::Image);
        const QString plain = b.text().trimmed();
        const double indent = (!structural && !plain.isEmpty() &&
                               plain != QString(QChar::ObjectReplacementCharacter))
            ? bodyMetrics.horizontalAdvance(QStringLiteral("中")) * m_firstLineIndentChars
            : 0.0;
        bf.setTextIndent(indent);
        // 全量重投影时先回到默认左对齐，避免移除 center 环境后残留旧对齐。
        bf.setAlignment(Qt::AlignLeft);
        if (node && node->type == NodeType::Image) bf.setAlignment(Qt::AlignHCenter);
        bc.setBlockFormat(bf);
    }

    // 对齐环境：center / flushleft / flushright 外壳被折叠，按锚点范围设置段落对齐
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (a.type != NodeType::Environment || a.viewEnd <= a.viewStart) continue;
        const AstNode* node = m_model->sourceMap().nodeById(it.key());
        if (!node) continue;
        const QString env = node->meta.value(QStringLiteral("env")).toString();
        Qt::Alignment align;
        if (env == QStringLiteral("center")) align = Qt::AlignHCenter;
        else if (env == QStringLiteral("flushright")) align = Qt::AlignRight;
        else if (env == QStringLiteral("flushleft")) align = Qt::AlignLeft;
        else if (env == QStringLiteral("justifying")) align = Qt::AlignJustify;
        else continue;

        const int from = m_projToView.value(a.viewStart, a.viewStart);
        const int to = m_projToView.value(a.viewEnd - 1, from);
        // 从包含 from 的块开始：环境起点可能落在段落内部（例如 \n 之后），
        // 若只比较 block.position() >= from，会把真正承载文字的块漏掉。
        QTextBlock b = document()->findBlock(from);
        for (; b.isValid() && b.position() <= to; b = b.next()) {
            QTextCursor bc(b);
            QTextBlockFormat bf = bc.blockFormat();
            bf.setAlignment(align);
            bc.setBlockFormat(bf);
        }
    }

    // 恢复光标 / 选区 / 滚动，保证模式切换与格式回写不丢失编辑位置
    const int proj = qBound(0, projHint, qMax(0, m_projToView.size() - 1));
    const int restored = m_projToView.value(proj, m_projToView.value(proj - 1, 0));
    QTextCursor c(document());
    const int safe = qBound(0, restored, qMax(0, document()->characterCount() - 1));
    c.setPosition(safe);
    if (selLen > 0) {
        c.setPosition(qMin(document()->characterCount() - 1, safe + selLen),
                      QTextCursor::KeepAnchor);
    }
    setTextCursor(c);
    verticalScrollBar()->setValue(vScroll);
    horizontalScrollBar()->setValue(hScroll);

    applySpellCheckMarks();
    m_rendering = false;
    highlightNode(QString());
    endHover();
}

void VisualEditor::setSpellCheckEnabled(bool enabled) {
    m_spellCheckEnabled = enabled && SpellCheckService::available();
    if (m_model) renderProjection();
}

void VisualEditor::applySpellCheckMarks() {
    if (!m_spellCheckEnabled || !m_model) return;
    const QVector<SpellIssue> issues =
        SpellCheckService::checkEnglish(m_model->project().viewText);
    if (issues.isEmpty()) return;
    QTextCharFormat fmt;
    fmt.setUnderlineStyle(QTextCharFormat::SpellCheckUnderline);
    fmt.setUnderlineColor(QColor(QStringLiteral("#C0392B")));
    for (const SpellIssue& issue : issues) {
        const int from = m_projToView.value(issue.start, -1);
        const int to = m_projToView.value(qMin(issue.start + issue.length,
                                               m_projToView.size() - 1), -1);
        if (from < 0 || to < from) continue;
        QTextCursor c(document());
        c.setPosition(from);
        c.setPosition(to + 1, QTextCursor::KeepAnchor);
        c.mergeCharFormat(fmt);
    }
}

bool VisualEditor::viewSelectionToSource(int* pos, int* len) const {
    const QTextCursor c = textCursor();
    const int vs = c.selectionStart();
    const int ve = c.selectionEnd();
    return mapViewRangeToSource(vs, qMax(0, ve - vs), pos, len);
}

void VisualEditor::setLayoutOptions(double lineHeight, int paragraphBottomPx) {
    m_lineHeight = qBound(0.8, lineHeight, 4.0);
    m_paragraphBottomPx = qBound(0, paragraphBottomPx, 48);
    if (m_model) renderProjection();
}

void VisualEditor::setFirstLineIndentChars(int chars) {
    m_firstLineIndentChars = qBound(0, chars, 8);
    if (m_model) renderProjection();
}

void VisualEditor::setParagraphLayout(int indentChars, double lineHeight,
                                     int paragraphBottomPx) {
    m_firstLineIndentChars = qBound(0, indentChars, 8);
    m_lineHeight = qBound(0.8, lineHeight, 4.0);
    m_paragraphBottomPx = qBound(0, paragraphBottomPx, 48);
    if (m_model) renderProjection();
}

void VisualEditor::setResourceDirectory(const QString& directory) {
    const QString cleaned = QDir::cleanPath(directory);
    if (cleaned == m_resourceDirectory) return;
    m_resourceDirectory = cleaned;
    if (m_model) renderProjection();
}

void VisualEditor::setCitationLabels(const QHash<QString, QString>& labels) {
    m_citationLabels = labels;
    if (m_model) renderProjection();
}

void VisualEditor::applyFormat(FormatKind kind, const QVariant& arg) {
    if (!m_model || m_rendering || m_applying) return;
    if (kind == FormatKind::LineSpacing || kind == FormatKind::ParagraphSpacing) {
        const QString src = m_model->source();
        const FormatResult r = kind == FormatKind::LineSpacing
            ? FormatCommands::setLineSpacing(src, arg.toDouble())
            : FormatCommands::setParagraphSpacing(src, arg.toDouble());
        if (!r.ok || !r.changed) {
            if (!r.error.isEmpty()) emit messageRequested(r.error);
            return;
        }
        m_applying = true;
        m_model->replaceAll(r.newSource, r.label);
        renderProjection();
        m_applying = false;
        emit sourceEdited(-1);
        return;
    }
    int srcPos = 0;
    int srcLen = 0;
    if (!viewSelectionToSource(&srcPos, &srcLen)) {
        emit messageRequested(QStringLiteral("引用、公式、表格/图片对象不能直接施加文字格式"));
        return;
    }

    const QString src = m_model->source();
    FormatResult r;
    switch (kind) {
    case FormatKind::Bold:
        r = FormatCommands::toggleInline(src, srcPos, srcLen, QStringLiteral("textbf")); break;
    case FormatKind::Italic:
        r = FormatCommands::toggleInline(src, srcPos, srcLen, QStringLiteral("emph")); break;
    case FormatKind::Underline:
        r = FormatCommands::toggleInline(src, srcPos, srcLen, QStringLiteral("underline")); break;
    case FormatKind::H1:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 1); break;
    case FormatKind::H2:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 2); break;
    case FormatKind::H3:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 3); break;
    case FormatKind::H4:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 4); break;
    case FormatKind::H5:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 5); break;
    case FormatKind::H6:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 6); break;
    case FormatKind::Normal:
        r = FormatCommands::setHeading(src, srcPos, srcLen, 0); break;
    case FormatKind::Size:
        r = FormatCommands::setSize(src, srcPos, srcLen, arg.toInt()); break;
    case FormatKind::Color:
        r = FormatCommands::setColor(src, srcPos, srcLen, arg.toString()); break;
    case FormatKind::AlignLeft:
        r = FormatCommands::toggleAlignment(src, srcPos, srcLen, QStringLiteral("flushleft")); break;
    case FormatKind::AlignCenter:
        r = FormatCommands::toggleAlignment(src, srcPos, srcLen, QStringLiteral("center")); break;
    case FormatKind::AlignRight:
        r = FormatCommands::toggleAlignment(src, srcPos, srcLen, QStringLiteral("flushright")); break;
    case FormatKind::AlignJustify:
        r = FormatCommands::toggleAlignment(src, srcPos, srcLen, QStringLiteral("justify")); break;
    case FormatKind::Bullet:
        r = FormatCommands::toggleList(src, srcPos, srcLen, false); break;
    case FormatKind::Number:
        r = FormatCommands::toggleList(src, srcPos, srcLen, true); break;
    }
    if (!r.ok || !r.changed) return;

    m_applying = true;
    m_model->replaceAll(r.newSource, r.label);
    const int projStart = m_model->sourceMap().sourceCursorToView(r.cursorAfter);
    renderProjection(projStart);

    if (r.selectionAfter > 0) {
        const int projEnd = m_model->sourceMap().sourceCursorToView(
            qMin(r.cursorAfter + r.selectionAfter, int(r.newSource.size())));
        const int vStart = m_projToView.value(projStart, m_projToView.value(projStart - 1, 0));
        const int vEnd = m_projToView.value(projEnd, vStart);
        QTextCursor c(document());
        c.setPosition(qBound(0, vStart, document()->characterCount() - 1));
        c.setPosition(qBound(0, vEnd, document()->characterCount() - 1), QTextCursor::KeepAnchor);
        setTextCursor(c);
    }
    m_applying = false;
    emit sourceEdited(r.cursorAfter);
}

namespace {

const AstNode* headingContaining(const AstNode* node, int sourcePos) {
    if (!node || sourcePos < node->start || sourcePos >= node->end) return nullptr;
    if (node->type == NodeType::Heading) return node;
    for (const auto& child : node->children) {
        if (const AstNode* hit = headingContaining(child.data(), sourcePos)) return hit;
    }
    return nullptr;
}

} // namespace

void VisualEditor::insertLatexSnippet(const QString& snippet) {
    if (!m_model || m_rendering || m_applying || snippet.isEmpty()) return;
    int srcPos = 0;
    int srcLen = 0;
    if (!viewSelectionToSource(&srcPos, &srcLen)) {
        emit messageRequested(QStringLiteral("当前位置受保护，无法插入对象"));
        return;
    }

    QString payload = snippet;
    const bool blockSnippet =
        snippet.startsWith(QStringLiteral("\\begin{tabular}")) ||
        snippet.startsWith(QStringLiteral("\\includegraphics"));
    if (blockSnippet && srcLen == 0) {
        // 块级对象不能落进标题参数，否则会生成
        // \section{\includegraphics...\begin{tabular}...} 这种非法源码。
        const AstNode* heading = headingContaining(m_model->ast().data(), srcPos);
        if (heading && srcPos < heading->end) {
            srcPos = heading->end;
            const QString source = m_model->source();
            if (srcPos > 0 && source.at(srcPos - 1) != QLatin1Char('\n')) {
                payload.prepend(QStringLiteral("\n\n"));
            }
            if (!payload.endsWith(QLatin1Char('\n'))) {
                payload.append(QStringLiteral("\n\n"));
            }
        }
    }

    m_applying = true;
    m_model->applyEdit(srcPos, srcLen, payload, QStringLiteral("insert-object"));
    const int newSrcPos = srcPos + payload.size();
    renderProjection(m_model->sourceMap().sourceCursorToView(newSrcPos));
    m_applying = false;
    emit sourceEdited(newSrcPos);
}

void VisualEditor::emitCursorNodeIfChanged() {
    const QString id = nodeIdAtViewPos(textCursor().position());
    if (id == m_cursorNodeId) return;
    m_cursorNodeId = id;
    emit cursorNodeChanged(id);
}

bool VisualEditor::mapViewRangeToSource(int viewPos, int viewLen,
                                        int* srcPos, int* srcRemoved) const {
    if (!m_model) return false;
    const Projection& p = m_model->project();
    // 注意：viewPos 可以等于末尾（文末插入），不能在此按 m_projToView 大小拒绝。
    if (viewPos < 0) return false;

    // 文末插入：光标在最后一个可视字符之后时没有 viewToProj 条目，
    // 直接映射到投影末尾对应的源码位置（受保护对象则取其源码结束点）。
    if (viewPos >= m_viewToProj.size() && !p.viewText.isEmpty()) {
        const int lastProj = p.viewText.size() - 1;
        for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
            const Anchor& a = it.value();
            if (a.kind == RenderKind::Text ||
                lastProj < a.viewStart || lastProj >= a.viewEnd) continue;
            const AstNode* node = m_model->sourceMap().nodeById(it.key());
            *srcPos = node ? node->end : p.viewToSource.value(a.viewStart, 0);
            *srcRemoved = 0;
            return true;
        }
        *srcPos = p.viewToSource.value(lastProj, 0) + 1;
        *srcRemoved = 0;
        return true;
    }

    // 起点必须落在可直接编辑的普通文本上：若命中受保护对象则拒绝。
    const int startProj = m_viewToProj.value(viewPos, -1);
    if (startProj < 0) return false;
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (a.kind != RenderKind::Text &&
            startProj >= a.viewStart && startProj < a.viewEnd) {
            return false;
        }
    }
    if (viewLen <= 0) {
        *srcPos = p.viewToSource.value(startProj, 0);
        *srcRemoved = 0;
        return true;
    }

    const int endView = qMin(viewPos + viewLen - 1, m_projToView.size() - 1);
    const int endProj = m_viewToProj.value(endView, startProj);
    // 删除区间若覆盖受保护对象同样拒绝。
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (a.kind != RenderKind::Text &&
            endProj >= a.viewStart && endProj < a.viewEnd) {
            return false;
        }
    }
    const int s0 = p.viewToSource.value(startProj, 0);
    const int s1 = p.viewToSource.value(endProj, s0);
    *srcPos = s0;
    // endProj 是选区最后一个可见字符（inclusive），对应源码也要包含该字符本身。
    // 旧实现用 s1 - s0，会把选区末字符漏掉；复制/加粗/着色都会表现成“少一个字”。
    *srcRemoved = qBound(0, s1 - s0 + 1, int(p.sourceToView.size()) - 1 - s0);
    return true;
}

void VisualEditor::onContentsChanged(int position, int charsRemoved, int charsAdded) {
    Q_UNUSED(position);
    Q_UNUSED(charsRemoved);
    Q_UNUSED(charsAdded);
    if (m_imeComposing) return;
    syncDocumentToSource();
}

void VisualEditor::syncDocumentToSource() {
    if (m_rendering || m_applying || !m_model) return;

    // 全量对比：投影需先折叠为与 toPlainText() 一致的对象占位表示。
    const QString now = toPlainText();
    const Projection& p = m_model->project();
    const QString before = projectionAsDocumentText(p);

    int prefix = 0;
    const int minLen = qMin(now.size(), before.size());
    while (prefix < minLen && now.at(prefix) == before.at(prefix)) ++prefix;
    int suffix = 0;
    while (suffix < minLen - prefix &&
           now.at(now.size() - 1 - suffix) == before.at(before.size() - 1 - suffix)) {
        ++suffix;
    }
    const int removedInView = before.size() - prefix - suffix;
    const int viewPos = prefix;
    const QString inserted = now.mid(prefix, now.size() - prefix - suffix);

    if (removedInView == 0 && inserted.isEmpty()) return;

    // QTextDocument 中芯片折叠为一个 U+FFFC，而投影里是完整展示标签。
    // 先把折叠视图坐标映射回投影坐标，再交给模型统一处理区间保护与源码回写。
    int projPos = -1;
    int removedInProj = 0;

    if (m_viewToProj.isEmpty() || viewPos >= m_viewToProj.size()) {
        // 文末插入：最后一个可见字符之后；若末字符是受保护芯片，则取其展示区间末尾。
        if (p.viewText.isEmpty()) {
            projPos = 0;
        } else {
            const int lastProj = p.viewText.size() - 1;
            projPos = p.viewText.size();
            for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
                const Anchor& a = it.value();
                if (a.kind == RenderKind::Text ||
                    lastProj < a.viewStart || lastProj >= a.viewEnd) continue;
                projPos = a.viewEnd;
                break;
            }
        }
    } else {
        projPos = m_viewToProj.value(viewPos, -1);
        if (projPos < 0) projPos = 0;
        if (removedInView > 0) {
            // 使用最后一个被删的可见视图字符，不能用 m_projToView 的大小作上界。
            const int lastView = qBound(viewPos, viewPos + removedInView - 1,
                                        m_viewToProj.size() - 1);
            const int lastProj = m_viewToProj.value(lastView, projPos);
            removedInProj = qMax(1, lastProj - projPos + 1);
        }
    }

    QString error;
    int newSrcPos = 0;
    m_applying = true;
    const bool ok = m_model->applyProjectionRangeEdit(
        projPos, removedInProj, inserted, &error, &newSrcPos);
    if (!ok) {
        // 受保护片段：回退到投影，提示用户用受控编辑器。
        renderProjection();
        m_applying = false;
        emit messageRequested(error.isEmpty()
                                  ? QStringLiteral("公式、引用或源码片段请用双击后的专用编辑器修改")
                                  : error);
        return;
    }

    renderProjection();

    // 恢复光标到映射后的源码位置。
    const int projPosAfter = m_model->sourceMap().sourceCursorToView(newSrcPos);
    const int viewTarget = m_projToView.value(projPosAfter,
                                              m_projToView.value(projPosAfter - 1, 0));
    QTextCursor c = textCursor();
    c.setPosition(qBound(0, viewTarget, document()->characterCount() - 1));
    setTextCursor(c);
    m_applying = false;

    emit sourceEdited(newSrcPos);
    emitCursorNodeIfChanged();
}

int VisualEditor::viewCursorToSource() const {
    if (!m_model) return 0;
    int pos = textCursor().position();
    int projPos = m_viewToProj.value(pos, -1);
    if (projPos < 0) projPos = m_viewToProj.value(qMax(0, pos - 1), pos);
    return m_model->sourceMap().viewCursorToSource(projPos);
}

QString VisualEditor::nodeIdAtViewPos(int viewPos) const {
    if (!m_model) return QString();
    int projPos = m_viewToProj.value(viewPos, -1);
    if (projPos < 0) projPos = m_viewToProj.value(qMax(0, viewPos - 1), -1);
    if (projPos < 0) return QString();

    const Projection& p = m_model->project();
    QString bestId;
    int bestPriority = -1;
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        const Anchor& a = it.value();
        if (!a.formattingOnly && a.viewStart <= projPos && projPos < a.viewEnd) {
            const int priority = a.kind == RenderKind::Text ? 3
                                 : a.kind == RenderKind::Placeholder ? 2 : 1;
            if (priority > bestPriority) {
                bestPriority = priority;
                bestId = it.key();
            }
        }
    }
    if (!bestId.isEmpty()) {
        if (bestId.endsWith(QStringLiteral(":head")) ||
            bestId.endsWith(QStringLiteral(":tail"))) {
            bestId.chop(5);
        }
        return bestId;
    }

    const int src = m_model->sourceMap().viewCursorToSource(projPos);
    const AstNode* n = m_model->sourceMap().nodeAtSource(src);
    return n ? n->id : QString();
}

bool VisualEditor::findText(const QString& text, bool backward) {
    if (text.isEmpty()) return false;
    QTextDocument::FindFlags flags;
    if (backward) flags |= QTextDocument::FindBackward;
    QTextCursor from = textCursor();
    if (!backward && from.hasSelection()) from.setPosition(from.selectionEnd());
    QTextCursor found = document()->find(text, from, flags);
    if (found.isNull()) {
        QTextCursor restart(document());
        if (backward) restart.movePosition(QTextCursor::End);
        found = document()->find(text, restart, flags);
    }
    if (found.isNull()) return false;
    setTextCursor(found);
    emitCursorNodeIfChanged();
    return true;
}

void VisualEditor::highlightNode(const QString& nodeId) {
    QList<QTextEdit::ExtraSelection> selections;
    if (!nodeId.isEmpty() && m_model && m_model->sourceMap().hasAnchor(nodeId)) {
        const Anchor a = m_model->sourceMap().anchor(nodeId);
        int from = m_projToView.value(a.viewStart, -1);
        int to = m_projToView.value(qMax(a.viewStart, a.viewEnd - 1), from);
        if (from >= 0 && to >= from) {
            QTextCursor c(document());
            c.setPosition(from);
            c.setPosition(qMin(to + 1, document()->characterCount() - 1),
                          QTextCursor::KeepAnchor);
            QTextEdit::ExtraSelection sel;
            sel.cursor = c;
            sel.format.setBackground(QColor("#dbeafe"));
            selections.append(sel);
        }
    }
    setExtraSelections(selections);
}

void VisualEditor::mousePressEvent(QMouseEvent* e) {
    QTextEdit::mousePressEvent(e);
    const QString id = nodeIdAtViewPos(textCursor().position());
    highlightNode(id);
    emit viewActivated();
    emitCursorNodeIfChanged();
    if (!id.isEmpty()) emit nodeSelected(id);
}

bool VisualEditor::eventFilter(QObject* obj, QEvent* e) {
    if (obj == viewport()) {
        if (e->type() == QEvent::MouseMove) {
            handleHover(static_cast<QMouseEvent*>(e)->position().toPoint());
        } else if (e->type() == QEvent::Leave) {
            endHover();
        }
    }
    return QTextEdit::eventFilter(obj, e);
}

void VisualEditor::mouseMoveEvent(QMouseEvent* e) {
    QTextEdit::mouseMoveEvent(e);
    handleHover(e->position().toPoint());
}

void VisualEditor::leaveEvent(QEvent* e) {
    QTextEdit::leaveEvent(e);
    endHover();
}

void VisualEditor::handleHover(const QPoint& viewportPos) {
    const int viewPos = cursorForPosition(viewportPos).position();
    const QString id = nodeIdAtViewPos(viewPos);
    const AstNode* node = m_model && !id.isEmpty()
                              ? m_model->sourceMap().nodeById(id) : nullptr;
    if (!node) {
        endHover();
        return;
    }

    const QPoint global = viewport()->mapToGlobal(viewportPos);
    if (node->type == NodeType::Cite) {
        m_hoverNodeId = id;
        // 占位节点整体锚到命令起点，正好落在 CitationService::citationAt 的区间内。
        emit citationHover(node->start, global);
        return;
    }

    if (m_hoverNodeId != id) {
        emit citationHoverEnd();
        const NodeCapability cap = NodeEditor::capability(node, m_model->source());
        QString hint = NodeEditor::describeNode(node);
        if (cap.textEditable) hint += QStringLiteral("：可在纸张页直接打字，或双击编辑");
        else if (cap.rawEditable) hint += QStringLiteral("：双击编辑原始 LaTeX（逐字节回写）");
        else if (cap.propertiesEditable) hint += QStringLiteral("：双击编辑属性；")
            + cap.reason;
        else hint += QStringLiteral("：") + cap.reason;
        QToolTip::showText(global, hint, this);
    }
    m_hoverNodeId = id;
}

void VisualEditor::endHover() {
    if (!m_hoverNodeId.isEmpty()) emit citationHoverEnd();
    QToolTip::hideText();
    m_hoverNodeId.clear();
}

void VisualEditor::mouseDoubleClickEvent(QMouseEvent* e) {
    // 基类双击会选中单词并移动 textCursor；用点击位置定位节点，避免落到相邻节点。
    const int hitPos = cursorForPosition(e->position().toPoint()).position();
    QTextEdit::mouseDoubleClickEvent(e);
    const QString id = nodeIdAtViewPos(hitPos);
    if (id.isEmpty()) return;
    const AstNode* node = m_model ? m_model->sourceMap().nodeById(id) : nullptr;
    const NodeCapability cap = NodeEditor::capability(node, m_model ? m_model->source() : QString());
    if (!cap.textEditable && !cap.propertiesEditable && !cap.rawEditable) {
        emit messageRequested(QStringLiteral("该节点不可可视化编辑：") + cap.reason);
        return;
    }
    emit editRequested(id, e->globalPosition().toPoint());
}

void VisualEditor::contextMenuEvent(QContextMenuEvent* e) {
    showWordContextMenu(e->pos(), e->globalPos());
}

bool VisualEditor::selectedSourceRange(int* srcPos, int* srcLen) const {
    if (!m_model || !srcPos || !srcLen) return false;
    const QTextCursor c = textCursor();
    if (!c.hasSelection()) {
        const QString id = nodeIdAtViewPos(c.position());
        const AstNode* node = m_model->sourceMap().nodeById(id);
        if (!node) return false;
        *srcPos = node->start;
        *srcLen = node->end - node->start;
        return true;
    }
    int pos = 0;
    int removed = 0;
    if (mapViewRangeToSource(c.selectionStart(), c.selectionEnd() - c.selectionStart(),
                             &pos, &removed)) {
        *srcPos = pos;
        *srcLen = removed;
        return true;
    }
    // 选区跨越受保护对象：用首尾字符的源码映射覆盖整段，至少保证复制/剪切可用。
    const int first = m_viewToProj.value(c.selectionStart(), -1);
    const int last = m_viewToProj.value(qMax(c.selectionStart(), c.selectionEnd() - 1), -1);
    if (first < 0 || last < first) return false;
    *srcPos = first;
    *srcLen = last - first + 1;
    return true;
}

void VisualEditor::copySelectionToClipboard(bool cut) {
    if (!m_model) return;
    int pos = 0;
    int len = 0;
    if (!selectedSourceRange(&pos, &len) || len <= 0) return;
    pos = qBound(0, pos, m_model->source().size());
    len = qBound(0, len, m_model->source().size() - pos);
    const QString text = m_model->source().mid(pos, len);
    QApplication::clipboard()->setText(text);
    if (!cut) return;

    m_applying = true;
    const Projection projection = m_model->applyEdit(pos, len, QString(),
                                                     QStringLiteral("visual-cut"));
    Q_UNUSED(projection);
    m_applying = false;
    renderProjection(pos);
    emit sourceEdited(pos);
}

void VisualEditor::pasteClipboardText() {
    if (!m_model) return;
    const QMimeData* data = QApplication::clipboard()->mimeData();
    if (!data || !data->hasText()) return;
    QString text = data->text();
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QChar('\r'), QChar('\n'));

    // Word 式粘贴：逐字符转义 LaTeX 特殊字符，避免 & % # 等直接破坏编译。
    QString escaped;
    escaped.reserve(text.size() + 16);
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '\\': escaped += QStringLiteral("\\textbackslash{}"); break;
        case '{': escaped += QStringLiteral("\\{"); break;
        case '}': escaped += QStringLiteral("\\}"); break;
        case '$': escaped += QStringLiteral("\\$"); break;
        case '&': escaped += QStringLiteral("\\&"); break;
        case '%': escaped += QStringLiteral("\\%"); break;
        case '#': escaped += QStringLiteral("\\#"); break;
        case '_': escaped += QStringLiteral("\\_"); break;
        case '^': escaped += QStringLiteral("\\^{}"); break;
        case '~': escaped += QStringLiteral("\\~{}"); break;
        default: escaped += ch; break;
        }
    }

    const QString latexText = escaped;
    int pos = 0;
    int len = 0;
    if (textCursor().hasSelection() && selectedSourceRange(&pos, &len)) {
        pos = qBound(0, pos, m_model->source().size());
        len = qBound(0, len, m_model->source().size() - pos);
        m_applying = true;
        m_model->applyEdit(pos, len, latexText, QStringLiteral("visual-paste"));
        m_applying = false;
        renderProjection(pos + latexText.size());
        emit sourceEdited(pos + latexText.size());
    } else {
        insertLatexSnippet(latexText);
    }
}

void VisualEditor::showWordContextMenu(const QPoint& viewportPos, const QPoint& globalPos) {
    const QTextCursor hit = cursorForPosition(viewportPos);
    const QTextCursor existing = textCursor();
    if (!existing.hasSelection() || hit.position() < existing.selectionStart() ||
        hit.position() >= existing.selectionEnd()) {
        setTextCursor(hit);
    }
    const QTextCursor current = textCursor();
    const QString nodeId = nodeIdAtViewPos(current.position());

    QMenu menu(this);
    menu.setToolTipsVisible(true);

    QAction* undo = menu.addAction(QStringLiteral("撤销"));
    undo->setShortcut(QKeySequence::Undo);
    undo->setEnabled(m_model && m_model->commands().canUndo());
    QAction* redo = menu.addAction(QStringLiteral("重做"));
    redo->setShortcut(QKeySequence::Redo);
    redo->setEnabled(m_model && m_model->commands().canRedo());
    menu.addSeparator();

    QAction* cut = menu.addAction(QStringLiteral("剪切"));
    cut->setShortcut(QKeySequence::Cut);
    cut->setEnabled(m_model && current.hasSelection());
    QAction* copy = menu.addAction(QStringLiteral("复制"));
    copy->setShortcut(QKeySequence::Copy);
    copy->setEnabled(m_model && (current.hasSelection() || !nodeId.isEmpty()));
    QAction* paste = menu.addAction(QStringLiteral("粘贴"));
    paste->setShortcut(QKeySequence::Paste);
    paste->setEnabled(QApplication::clipboard()->mimeData()
                      && QApplication::clipboard()->mimeData()->hasText());
    QAction* selectAllAction = menu.addAction(QStringLiteral("全选"));
    selectAllAction->setShortcut(QKeySequence::SelectAll);
    menu.addSeparator();

    QMenu* fontMenu = menu.addMenu(QStringLiteral("字体"));
    QAction* bold = fontMenu->addAction(QStringLiteral("加粗"));
    bold->setShortcut(QKeySequence::Bold);
    QAction* italic = fontMenu->addAction(QStringLiteral("斜体"));
    italic->setShortcut(QKeySequence::Italic);
    QAction* underline = fontMenu->addAction(QStringLiteral("下划线"));
    underline->setShortcut(QKeySequence::Underline);
    fontMenu->addSeparator();
    QMenu* sizeMenu = fontMenu->addMenu(QStringLiteral("字号"));
    QAction* size9 = sizeMenu->addAction(QStringLiteral("小五 · 9 pt"));
    QAction* size105 = sizeMenu->addAction(QStringLiteral("五号 · 10.5 pt"));
    QAction* size11 = sizeMenu->addAction(QStringLiteral("11 pt"));
    QAction* size12 = sizeMenu->addAction(QStringLiteral("小四 · 12 pt"));
    QAction* size14 = sizeMenu->addAction(QStringLiteral("四号 · 14 pt"));
    QAction* size16 = sizeMenu->addAction(QStringLiteral("三号 · 16 pt"));
    fontMenu->addSeparator();
    QMenu* colorMenu = fontMenu->addMenu(QStringLiteral("颜色"));
    QAction* black = colorMenu->addAction(QStringLiteral("黑色"));
    QAction* blue = colorMenu->addAction(QStringLiteral("主题蓝"));
    QAction* red = colorMenu->addAction(QStringLiteral("强调红"));
    QAction* gray = colorMenu->addAction(QStringLiteral("灰色"));

    QMenu* paragraphMenu = menu.addMenu(QStringLiteral("段落"));
    QAction* alignLeft = paragraphMenu->addAction(QStringLiteral("左对齐"));
    QAction* alignCenter = paragraphMenu->addAction(QStringLiteral("居中"));
    QAction* alignRight = paragraphMenu->addAction(QStringLiteral("右对齐"));
    QAction* alignJustify = paragraphMenu->addAction(QStringLiteral("两端对齐"));
    paragraphMenu->addSeparator();
    QMenu* lineMenu = paragraphMenu->addMenu(QStringLiteral("行距"));
    QAction* line10 = lineMenu->addAction(QStringLiteral("单倍行距"));
    QAction* line15 = lineMenu->addAction(QStringLiteral("1.5 倍行距"));
    QAction* line20 = lineMenu->addAction(QStringLiteral("2 倍行距"));
    QAction* line25 = lineMenu->addAction(QStringLiteral("2.5 倍行距"));
    QMenu* spacingMenu = paragraphMenu->addMenu(QStringLiteral("段后间距"));
    QAction* spacing0 = spacingMenu->addAction(QStringLiteral("无"));
    QAction* spacing6 = spacingMenu->addAction(QStringLiteral("6 px"));
    QAction* spacing12 = spacingMenu->addAction(QStringLiteral("12 px"));
    paragraphMenu->addSeparator();
    QAction* indent2 = paragraphMenu->addAction(QStringLiteral("首行缩进 2 字符"));
    QAction* indent0 = paragraphMenu->addAction(QStringLiteral("取消首行缩进"));

    QMenu* insertMenu = menu.addMenu(QStringLiteral("插入"));
    QAction* insertTable = insertMenu->addAction(QStringLiteral("表格…"));
    QAction* insertImage = insertMenu->addAction(QStringLiteral("图片…"));
    QAction* insertCitation = insertMenu->addAction(QStringLiteral("引用文献…"));
    menu.addSeparator();

    QAction* editNode = nullptr;
    QAction* insertAfter = nullptr;
    QAction* showSource = nullptr;
    QAction* copySource = nullptr;
    if (!nodeId.isEmpty()) {
        editNode = menu.addAction(QStringLiteral("编辑节点…"));
        insertAfter = menu.addAction(QStringLiteral("在此节点后插入…"));
        showSource = menu.addAction(QStringLiteral("在源码中显示"));
        copySource = menu.addAction(QStringLiteral("复制源码片段"));
    }

    QAction* chosen = menu.exec(globalPos);
    if (!chosen) return;

    if (chosen == undo) { emit undoRequested(); return; }
    if (chosen == redo) { emit redoRequested(); return; }
    if (chosen == cut) { copySelectionToClipboard(true); return; }
    if (chosen == copy) { copySelectionToClipboard(false); return; }
    if (chosen == paste) { pasteClipboardText(); return; }
    if (chosen == selectAllAction) { selectAll(); return; }

    if (chosen == bold) applyFormat(FormatKind::Bold, true);
    else if (chosen == italic) applyFormat(FormatKind::Italic, true);
    else if (chosen == underline) applyFormat(FormatKind::Underline, true);
    else if (chosen == size9) applyFormat(FormatKind::Size, 9.0);
    else if (chosen == size105) applyFormat(FormatKind::Size, 10.5);
    else if (chosen == size11) applyFormat(FormatKind::Size, 11.0);
    else if (chosen == size12) applyFormat(FormatKind::Size, 12.0);
    else if (chosen == size14) applyFormat(FormatKind::Size, 14.0);
    else if (chosen == size16) applyFormat(FormatKind::Size, 16.0);
    else if (chosen == black) applyFormat(FormatKind::Color, QStringLiteral("#111827"));
    else if (chosen == blue) applyFormat(FormatKind::Color, QStringLiteral("#2563EB"));
    else if (chosen == red) applyFormat(FormatKind::Color, QStringLiteral("#B91C1C"));
    else if (chosen == gray) applyFormat(FormatKind::Color, QStringLiteral("#64748B"));
    else if (chosen == alignLeft) applyFormat(FormatKind::AlignLeft, true);
    else if (chosen == alignCenter) applyFormat(FormatKind::AlignCenter, true);
    else if (chosen == alignRight) applyFormat(FormatKind::AlignRight, true);
    else if (chosen == alignJustify) applyFormat(FormatKind::AlignJustify, true);
    else if (chosen == line10) setLayoutOptions(1.0, m_paragraphBottomPx);
    else if (chosen == line15) setLayoutOptions(1.5, m_paragraphBottomPx);
    else if (chosen == line20) setLayoutOptions(2.0, m_paragraphBottomPx);
    else if (chosen == line25) setLayoutOptions(2.5, m_paragraphBottomPx);
    else if (chosen == spacing0) setLayoutOptions(m_lineHeight, 0);
    else if (chosen == spacing6) setLayoutOptions(m_lineHeight, 6);
    else if (chosen == spacing12) setLayoutOptions(m_lineHeight, 12);
    else if (chosen == indent2) setFirstLineIndentChars(2);
    else if (chosen == indent0) setFirstLineIndentChars(0);
    else if (chosen == insertTable) emit insertTableRequested();
    else if (chosen == insertImage) emit insertImageRequested();
    else if (chosen == insertCitation) emit insertCitationRequested();
    else if (chosen == editNode) {
        const AstNode* node = m_model ? m_model->sourceMap().nodeById(nodeId) : nullptr;
        const NodeCapability cap = NodeEditor::capability(node, m_model ? m_model->source() : QString());
        if (!cap.textEditable && !cap.propertiesEditable && !cap.rawEditable) {
            emit messageRequested(QStringLiteral("该节点不可可视化编辑：") + cap.reason);
        } else {
            emit editRequested(nodeId, globalPos);
        }
    } else if (chosen == insertAfter) {
        emit insertRequested(nodeId, globalPos);
    } else if (chosen == showSource && m_model) {
        const AstNode* node = m_model->sourceMap().nodeById(nodeId);
        if (node) emit showInSourceRequested(node->start);
    } else if (chosen == copySource && m_model) {
        const AstNode* node = m_model->sourceMap().nodeById(nodeId);
        if (node) {
            QApplication::clipboard()->setText(
                m_model->source().mid(node->start, node->end - node->start));
        }
    }
}

namespace {

bool formatKindForKey(const QKeyEvent* e, VisualEditor::FormatKind* kind) {
    if (!kind || !(e->modifiers() & Qt::ControlModifier)
        || (e->modifiers() & Qt::AltModifier)) {
        return false;
    }
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    switch (e->key()) {
    case Qt::Key_B: if (!shift) { *kind = VisualEditor::FormatKind::Bold; return true; } break;
    case Qt::Key_I: if (!shift) { *kind = VisualEditor::FormatKind::Italic; return true; } break;
    case Qt::Key_U: if (!shift) { *kind = VisualEditor::FormatKind::Underline; return true; } break;
    case Qt::Key_1: if (!shift) { *kind = VisualEditor::FormatKind::H1; return true; } break;
    case Qt::Key_2: if (!shift) { *kind = VisualEditor::FormatKind::H2; return true; } break;
    case Qt::Key_3: if (!shift) { *kind = VisualEditor::FormatKind::H3; return true; } break;
    case Qt::Key_L: if (!shift) { *kind = VisualEditor::FormatKind::AlignLeft; return true; } break;
    case Qt::Key_E: if (!shift) { *kind = VisualEditor::FormatKind::AlignCenter; return true; } break;
    case Qt::Key_R: if (!shift) { *kind = VisualEditor::FormatKind::AlignRight; return true; } break;
    case Qt::Key_7:
        if (shift) { *kind = VisualEditor::FormatKind::Bullet; return true; }
        break;
    case Qt::Key_8:
    case Qt::Key_Asterisk:
        if (shift) { *kind = VisualEditor::FormatKind::Number; return true; }
        break;
    default:
        break;
    }
    return false;
}

} // namespace

bool VisualEditor::handleFormatShortcut(QKeyEvent* e) {
    if ((e->modifiers() & Qt::ControlModifier) && !(e->modifiers() & Qt::AltModifier)) {
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        if (e->key() == Qt::Key_Z && !shift) {
            emit undoRequested();
            return true;
        }
        if (e->key() == Qt::Key_Y || (e->key() == Qt::Key_Z && shift)) {
            emit redoRequested();
            return true;
        }
    }
    FormatKind kind;
    if (!formatKindForKey(e, &kind)) return false;
    applyFormat(kind);
    return true;
}

bool VisualEditor::event(QEvent* e) {
    // QTextEdit 会把 Ctrl+E、Ctrl+Z 等解释为光标移动/本地撤销并接受
    // ShortcutOverride，导致父窗口动作收不到按键；这里声明由编辑器自己处理。
    if (e->type() == QEvent::ShortcutOverride) {
        auto* ke = static_cast<QKeyEvent*>(e);
        FormatKind kind;
        const bool history = (ke->modifiers() & Qt::ControlModifier)
            && !(ke->modifiers() & Qt::AltModifier)
            && (ke->key() == Qt::Key_Z || ke->key() == Qt::Key_Y);
        if (history || formatKindForKey(ke, &kind)) {
            ke->accept();
            return true;
        }
    }
    return QTextEdit::event(e);
}

void VisualEditor::keyPressEvent(QKeyEvent* e) {
    if (handleFormatShortcut(e)) {
        e->accept();
        emitCursorNodeIfChanged();
        return;
    }
    if (e->key() == Qt::Key_F2) {
        const QString id = nodeIdAtViewPos(textCursor().position());
        if (!id.isEmpty()) {
            const AstNode* node = m_model ? m_model->sourceMap().nodeById(id) : nullptr;
            const NodeCapability cap =
                NodeEditor::capability(node, m_model ? m_model->source() : QString());
            if (cap.textEditable || cap.propertiesEditable || cap.rawEditable) {
                emit editRequested(id, viewport()->mapToGlobal(QPoint(24, 24)));
                return;
            }
        }
    }
    QTextEdit::keyPressEvent(e);
    emitCursorNodeIfChanged();
}

void VisualEditor::inputMethodEvent(QInputMethodEvent* e) {
    // 中文输入法预编辑期间，QTextDocument 会反复插入/撤回候选文本。
    // 若此时回写并重渲染，会直接打断组字，表现为「排版模式无法输入中文」。
    const bool wasComposing = m_imeComposing;
    m_imeComposing = !e->preeditString().isEmpty();
    QTextEdit::inputMethodEvent(e);
    if (wasComposing && !m_imeComposing) {
        // 组字结束（提交或取消）：此时文档已是最终文本，统一同步一次。
        m_imeComposing = true;  // 防止基类内部信号递归触发
        syncDocumentToSource();
        m_imeComposing = false;
    }
}

} // namespace paper
