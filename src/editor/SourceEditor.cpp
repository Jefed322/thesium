#include "SourceEditor.h"
#include "DocumentModel.h"
#include "EditorInteraction.h"
#include "IncrementalParser.h"
#include "LatexCompleter.h"
#include "ui/Theme.h"
#include <QAbstractItemView>
#include <QCompleter>
#include <QPainter>
#include <QTextBlock>
#include <QFontMetrics>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QEvent>
#include <QColor>
#include <QRegularExpression>
#include <QStringListModel>
#include <QTextOption>

namespace paper {

// ---------------------------------------------------------------- 高亮器
LatexHighlighter::LatexHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent) {}

void LatexHighlighter::setSemanticRanges(const QVector<SemanticRange>& ranges) {
    m_ranges = ranges;
    rehighlight();
}

void LatexHighlighter::highlightBlock(const QString& text) {
    // AST 语义区间优先（标题、强调、数学、引用等），随后用正则补齐 token 级细节。
    const int blockStart = currentBlock().position();
    const int blockEnd = blockStart + text.size();
    for (const SemanticRange& range : m_ranges) {
        if (range.end <= blockStart || range.start >= blockEnd) continue;
        const int from = qMax(range.start, blockStart) - blockStart;
        const int to = qMin(range.end, blockEnd) - blockStart;
        if (to <= from) continue;
        QTextCharFormat semantic;
        switch (range.type) {
        case NodeType::Heading:
            semantic.setForeground(QColor(theme::tokenColor("accent")));
            semantic.setFontWeight(QFont::Bold);
            break;
        case NodeType::Emphasis:
            semantic.setFontItalic(true);
            break;
        case NodeType::MathInline:
        case NodeType::MathDisplay:
            semantic.setForeground(QColor(theme::tokenColor("mathTeal")));
            break;
        case NodeType::Cite:
        case NodeType::Ref:
        case NodeType::Label:
            semantic.setForeground(QColor(theme::tokenColor("accentText")));
            semantic.setFontWeight(QFont::Bold);
            break;
        case NodeType::Comment:
            semantic.setForeground(QColor(theme::tokenColor("textMuted")));
            semantic.setFontItalic(true);
            break;
        case NodeType::Table:
        case NodeType::Image:
        case NodeType::Verbatim:
            semantic.setBackground(QColor(theme::tokenColor("surface2")));
            break;
        default:
            continue;
        }
        setFormat(from, to - from, semantic);
    }

    // 正则骨架兜底：命令、注释、数学、引用。
    // 语义色统一取 Design Token，与可视化视图、芯片保持一致
    QTextCharFormat cmd;
    cmd.setForeground(QColor(theme::tokenColor("mathText")));
    QTextCharFormat comment;
    comment.setForeground(QColor(theme::tokenColor("textMuted")));
    comment.setFontItalic(true);
    QTextCharFormat math;
    math.setForeground(QColor(theme::tokenColor("mathTeal")));
    QTextCharFormat cite;
    cite.setForeground(QColor(theme::tokenColor("accentText")));
    cite.setFontWeight(QFont::Bold);

    // 注释（% 到行尾，排除 \%）
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('%') && (i == 0 || text.at(i - 1) != QLatin1Char('\\'))) {
            setFormat(i, text.size() - i, comment);
            break;
        }
    }

    // 命令 \word
    static const QRegularExpression reCmd(QStringLiteral("\\\\[A-Za-z@]+"));
    auto it = reCmd.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString cmdName = m.captured().mid(1);
        if (cmdName == QStringLiteral("cite")) {
            setFormat(m.capturedStart(), m.capturedLength(), cite);
        } else {
            setFormat(m.capturedStart(), m.capturedLength(), cmd);
        }
    }

    // $...$ 数学
    bool inMath = false;
    int mathStart = 0;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('$') && (i == 0 || text.at(i - 1) != QLatin1Char('\\'))) {
            if (!inMath) { inMath = true; mathStart = i; }
            else {
                setFormat(mathStart, i - mathStart + 1, math);
                inMath = false;
            }
        }
    }
}

namespace {

void collectSemanticRanges(const AstNode::Ptr& node, QVector<SemanticRange>& out) {
    if (!node) return;
    switch (node->type) {
    case NodeType::Heading:
    case NodeType::Emphasis:
    case NodeType::MathInline:
    case NodeType::MathDisplay:
    case NodeType::Cite:
    case NodeType::Ref:
    case NodeType::Label:
    case NodeType::Comment:
    case NodeType::Table:
    case NodeType::Image:
    case NodeType::Verbatim:
        out.append({node->start, node->end, node->type});
        break;
    default:
        break;
    }
    for (const AstNode::Ptr& child : node->children) collectSemanticRanges(child, out);
}

} // namespace

// ---------------------------------------------------------------- 行号区
class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(SourceEditor* editor) : QWidget(editor), m_editor(editor) {}
    QSize sizeHint() const override { return QSize(m_editor->lineNumberAreaWidth(), 0); }
protected:
    void paintEvent(QPaintEvent* e) override { m_editor->paintLineNumbers(e); }
private:
    SourceEditor* m_editor;
};

// ---------------------------------------------------------------- 编辑器
SourceEditor::SourceEditor(QWidget* parent) : QPlainTextEdit(parent) {
    m_lineNumberArea = new LineNumberArea(this);
    // 显式等宽字体栈 + 中文回退：避免 systemFont(FixedFont) 在异机/离屏下回退成比例字体
    QFont mono;
    mono.setFamilies(theme::MonoFonts);
    mono.setPointSize(10);
    setFont(mono);
    setTabStopDistance(40);
    // 源码视图按编辑器可视宽度软换行；行号仍按逻辑行绘制，
    // 一个逻辑行折成多显示行时只在首行标一次号，符合 IDE/Word 习惯。
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);
    m_highlighter = new LatexHighlighter(document());

    m_completionModel = new QStringListModel(this);
    m_completer = new QCompleter(m_completionModel, this);
    m_completer->setWidget(this);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);

    connect(this, &QPlainTextEdit::blockCountChanged,
            this, [this]() { updateViewportMargins(); });
    connect(this, &QPlainTextEdit::updateRequest,
            this, &SourceEditor::updateLineNumberArea);
    connect(this, &QPlainTextEdit::textChanged,
            this, &SourceEditor::onTextChanged);
    updateViewportMargins();
}

void SourceEditor::updateViewportMargins() {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

int SourceEditor::lineNumberAreaWidth() const {
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) { max /= 10; ++digits; }
    const QFontMetrics fm(fontMetrics());
    return 12 + fm.horizontalAdvance(QString(digits, QLatin1Char('9')));
}

void SourceEditor::resizeEvent(QResizeEvent* e) {
    QPlainTextEdit::resizeEvent(e);
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(
        QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
    // 宽度变化会改变软换行位置，行号区必须整块重绘。
    m_lineNumberArea->update();
    updateViewportMargins();
}

void SourceEditor::paintLineNumbers(QPaintEvent* event) {
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), QColor(theme::tokenColor("surface2")));
    painter.setPen(QColor(theme::tokenColor("textMuted")));

    QTextBlock block = firstVisibleBlock();
    int line = block.blockNumber() + 1;
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const QString num = QString::number(line);
            if (m_errorLines.contains(line)) {
                painter.fillRect(0, top, m_lineNumberArea->width(),
                                 static_cast<int>(blockBoundingRect(block).height()),
                                 QColor(theme::tokenColor("dangerSoft")));
                painter.setPen(QColor(theme::tokenColor("dangerText")));
            } else {
                painter.setPen(QColor(theme::tokenColor("textMuted")));
            }
            painter.drawText(0, top, m_lineNumberArea->width() - 4,
                             static_cast<int>(blockBoundingRect(block).height()),
                             Qt::AlignRight, num);
        }
        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++line;
    }
}

void SourceEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) m_lineNumberArea->scroll(0, dy);
    else m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    if (rect.contains(viewport()->rect())) updateViewportMargins();
}

void SourceEditor::setModel(DocumentModel* model) {
    m_model = model;
    if (m_model) setSourceSilently(m_model->source());
}

void SourceEditor::setErrorLines(const QSet<int>& lines) {
    m_errorLines = lines;
    m_lineNumberArea->update();
}

void SourceEditor::setSourceSilently(const QString& source) {
    m_updating = true;
    QTextCursor cursor = textCursor();
    const int pos = cursor.position();
    setPlainText(source);
    cursor.setPosition(qMin(pos, source.size()));
    setTextCursor(cursor);
    m_updating = false;
    refreshIdeHelpers();
}

void SourceEditor::setLintEnabled(bool enabled) {
    m_lintEnabled = enabled;
    refreshIdeHelpers();
}

QVector<SemanticRange> SourceEditor::semanticRanges() const {
    return m_highlighter ? m_highlighter->semanticRanges() : QVector<SemanticRange>{};
}

void SourceEditor::refreshIdeHelpers() {
    if (m_refreshingIde) return;
    m_refreshingIde = true;
    const QString source = toPlainText();
    IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(source);
    QVector<SemanticRange> ranges;
    collectSemanticRanges(ast, ranges);
    m_highlighter->setSemanticRanges(ranges);
    m_foldRanges = CodeFolding::ranges(source);
    m_lintIssues = m_lintEnabled ? LiveLinter::lint(source) : QVector<LintIssue>{};
    QSet<int> errorLines;
    for (const LintIssue& issue : m_lintIssues) {
        if (issue.error.kind == QStringLiteral("error")) errorLines.insert(issue.error.line);
    }
    setErrorLines(errorLines);
    m_refreshingIde = false;
}

void SourceEditor::onTextChanged() {
    if (m_updating || m_refreshingIde) return;
    refreshIdeHelpers();
    emit sourceChanged(textCursor().position());
}

void SourceEditor::selectColumn(int anchorPos, int cursorPos) {
    const ColumnSelection selection = EditorInteraction::columnSelection(
        toPlainText(), anchorPos, cursorPos);
    QTextCursor cursor = textCursor();
    cursor.setPosition(selection.start);
    cursor.setPosition(selection.end, QTextCursor::KeepAnchor);
    setTextCursor(cursor);
}

void SourceEditor::insertAtCursors(const QVector<int>& positions, const QString& text) {
    QVector<int> newCursors;
    const QString source = EditorInteraction::applyMultiCursor(toPlainText(), positions, text,
                                                               &newCursors);
    setPlainText(source);
    if (!newCursors.isEmpty()) {
        QTextCursor cursor = textCursor();
        cursor.setPosition(newCursors.last());
        setTextCursor(cursor);
    }
}

void SourceEditor::keyPressEvent(QKeyEvent* e) {
    // 智能缩进：\begin{...} 后自动增加一级，\end{...} 行减少一级。
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const int pos = textCursor().position();
        const QString indent = EditorInteraction::indentForNextLine(toPlainText(), pos);
        insertPlainText(QStringLiteral("\n") + indent);
        return;
    }
    // Tab 插入两个空格（LaTeX 习惯）
    if (e->key() == Qt::Key_Tab) {
        insertPlainText(QStringLiteral("  "));
        return;
    }
    QPlainTextEdit::keyPressEvent(e);
    if (!e->text().isEmpty() || e->key() == Qt::Key_Backspace) {
        const QVector<CompletionItem> items =
            LatexCompleter::suggest(toPlainText(), textCursor().position());
        if (!items.isEmpty()) {
            QStringList labels;
            for (const CompletionItem& item : items) labels << item.display;
            m_completionModel->setStringList(labels);
            if (!m_completer->popup()->isVisible()) m_completer->complete();
        }
    }
}

void SourceEditor::mouseMoveEvent(QMouseEvent* e) {
    QPlainTextEdit::mouseMoveEvent(e);
    const QPoint local = e->pos();
    const QTextCursor cursor = cursorForPosition(local);
    emit citationHover(cursor.position(), viewport()->mapToGlobal(local));
}

void SourceEditor::leaveEvent(QEvent* e) {
    QPlainTextEdit::leaveEvent(e);
    emit citationHoverEnd();
}

} // namespace paper
