#pragma once

#include "AstNode.h"
#include "CodeFolding.h"
#include "LiveLinter.h"

#include <QPlainTextEdit>
#include <QPoint>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QVector>

class QCompleter;
class QEvent;
class QMouseEvent;
class QStringListModel;

namespace paper {

class DocumentModel;

struct SemanticRange {
    int start = 0;
    int end = 0;
    NodeType type = NodeType::Text;
};

/** LaTeX 语法高亮器（源码视图）：正则骨架 + AST 语义区间精准着色。 */
class LatexHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit LatexHighlighter(QTextDocument* parent = nullptr);
    void setSemanticRanges(const QVector<SemanticRange>& ranges);
    QVector<SemanticRange> semanticRanges() const { return m_ranges; }

protected:
    void highlightBlock(const QString& text) override;

private:
    QVector<SemanticRange> m_ranges;
};

/**
 * 源码视图：QPlainTextEdit 子类 + 自绘行号 + 语法高亮 + 错误标记。
 * 纯原生，不依赖任何 Web 组件。
 */
class SourceEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit SourceEditor(QWidget* parent = nullptr);

    void setModel(DocumentModel* model);
    void setErrorLines(const QSet<int>& lines);

    /** 外部更新文本时避免回环触发 textChanged。 */
    void setSourceSilently(const QString& source);

    /** 刷新补全索引、折叠区间与实时诊断；由文本变化自动触发，也可手动调用。 */
    void refreshIdeHelpers();
    void setLintEnabled(bool enabled);
    QVector<LintIssue> lintIssues() const { return m_lintIssues; }
    QVector<FoldRange> foldRanges() const { return m_foldRanges; }
    QVector<SemanticRange> semanticRanges() const;

    /** 列选与多光标入口：由 Alt+拖拽/多光标动作在 P6 中接线。 */
    void selectColumn(int anchorPos, int cursorPos);
    void insertAtCursors(const QVector<int>& positions, const QString& text);

signals:
    void sourceChanged(int cursorPos);
    /** 鼠标悬停到源码某位置，由主窗口判断是否落在 \cite 片段并显示卡片。 */
    void citationHover(int offset, QPoint globalPos);
    void citationHoverEnd();

protected:
    void resizeEvent(QResizeEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;

private slots:
    void onTextChanged();
    void updateLineNumberArea(const QRect& rect, int dy);
    void paintLineNumbers(QPaintEvent* event);

private:
    friend class LineNumberArea;  // 行号区需要访问宽度计算与绘制函数
    void updateViewportMargins();
    int lineNumberAreaWidth() const;
    DocumentModel* m_model = nullptr;
    QWidget* m_lineNumberArea = nullptr;
    QSet<int> m_errorLines;
    bool m_updating = false;
    bool m_refreshingIde = false;
    bool m_lintEnabled = true;
    QCompleter* m_completer = nullptr;
    QStringListModel* m_completionModel = nullptr;
    LatexHighlighter* m_highlighter = nullptr;
    QVector<LintIssue> m_lintIssues;
    QVector<FoldRange> m_foldRanges;
};

} // namespace paper
