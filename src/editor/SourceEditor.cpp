#include "SourceEditor.h"
#include "DocumentModel.h"
#include "ui/Theme.h"
#include <QPainter>
#include <QTextBlock>
#include <QFontMetrics>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QEvent>
#include <QColor>
#include <QRegularExpression>
#include <QTextOption>

namespace paper {

// ---------------------------------------------------------------- 高亮器
LatexHighlighter::LatexHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent) {}

void LatexHighlighter::highlightBlock(const QString& text) {
    // 极简高亮骨架：命令、注释、数学、引用。
    // S1 阶段将改为基于增量 AST 精准着色。
    // 语义色统一取 Design Token，与可视化视图、芯片保持一致
    QTextCharFormat cmd;
    cmd.setForeground(QColor(theme::color::Math));
    QTextCharFormat comment;
    comment.setForeground(QColor(theme::color::TextMuted));
    comment.setFontItalic(true);
    QTextCharFormat math;
    math.setForeground(QColor(QStringLiteral("#0F766E")));
    QTextCharFormat cite;
    cite.setForeground(QColor(theme::color::Cite));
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
    new LatexHighlighter(document());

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
    painter.fillRect(event->rect(), QColor(theme::color::Surface2));
    painter.setPen(QColor(theme::color::TextMuted));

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
                                 QColor(theme::color::DangerSoft));
                painter.setPen(QColor(theme::color::Danger));
            } else {
                painter.setPen(QColor(theme::color::TextMuted));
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
}

void SourceEditor::onTextChanged() {
    if (m_updating) return;
    emit sourceChanged(textCursor().position());
}

void SourceEditor::keyPressEvent(QKeyEvent* e) {
    // Tab 插入两个空格（LaTeX 习惯）
    if (e->key() == Qt::Key_Tab) {
        insertPlainText(QStringLiteral("  "));
        return;
    }
    QPlainTextEdit::keyPressEvent(e);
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
