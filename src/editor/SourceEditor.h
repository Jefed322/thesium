#pragma once

#include <QPlainTextEdit>
#include <QPoint>
#include <QSyntaxHighlighter>

class QEvent;
class QMouseEvent;

namespace paper {

class DocumentModel;

/** LaTeX 语法高亮器（源码视图）。 */
class LatexHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    explicit LatexHighlighter(QTextDocument* parent = nullptr);

protected:
    void highlightBlock(const QString& text) override;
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
};

} // namespace paper
