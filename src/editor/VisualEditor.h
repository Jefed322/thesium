#pragma once

#include <QHash>
#include <QInputMethodEvent>
#include <QPoint>
#include <QTextEdit>
#include <QVariant>
#include <QVector>

namespace paper {

class DocumentModel;

/**
 * 可视化视图：类 Word 的可编辑渲染视图（基于 QTextDocument）。
 *
 * 标题/正文/强调可在原位直接打字；公式、引用、opaque 片段渲染为受保护对象，
 * 双击后由 NodeEditor 受控编辑。任何编辑都经 DocumentModel 回写 canonical 源码，
 * 源码始终是唯一真相。
 */
class VisualEditor : public QTextEdit {
    Q_OBJECT

public:
    enum class FormatKind {
        Bold, Italic, Underline,
        H1, H2, H3, H4, H5, H6, Normal,
        Size, Color,
        AlignLeft, AlignCenter, AlignRight, AlignJustify,
        Bullet, Number, LineSpacing, ParagraphSpacing
    };

    /** 类 Word 视觉排版参数（只影响呈现，不改变源码）；默认 1.6 倍行距、段后 4px。 */
    void setLayoutOptions(double lineHeight, int paragraphBottomPx);
    /** 正文首行缩进字符数（仅视觉，不改源码）。 */
    void setFirstLineIndentChars(int chars);
    /** 一次性设置视觉行距、段后间距、首行缩进并重渲染。 */
    void setParagraphLayout(int indentChars, double lineHeight, int paragraphBottomPx);
    /** 图片相对路径基准目录（通常为主 .tex 所在目录）。 */
    void setResourceDirectory(const QString& directory);
    /**
     * 更新引用显示标签：键为逗号连接的 cite key 组，值为按当前引用格式
     * 计算出的显示文本（如 [1,2] 或 (Knuth, 1984)）。只影响呈现，不改源码。
     */
    void setCitationLabels(const QHash<QString, QString>& labels);
    /** 轻量英文拼写提示（只读标注，不改源码与 SourceMap）；词典缺失时静默关闭。 */
    void setSpellCheckEnabled(bool enabled);

    explicit VisualEditor(QWidget* parent = nullptr);
    ~VisualEditor() override;

    void setModel(DocumentModel* model);
    void renderProjection();
    /** 重渲染并恢复到指定投影位置（SourceMap 的 view 坐标）；-1 表示保留当前光标。 */
    void renderProjection(int projPosHint);

    /** 把视图光标位置（对象占 1 字符）映射回源码 offset。 */
    int viewCursorToSource() const;
    /** 当前视图选区 → 源码区间；命中受保护对象返回 false。 */
    bool viewSelectionToSource(int* pos, int* len) const;

    /** 对当前选区施加 Office 式格式，统一回写 LaTeX 源码。 */
    void applyFormat(FormatKind kind, const QVariant& arg = QVariant());
    /** 在选区处插入 LaTeX 片段（表格/图片等受保护对象由解析器负责呈现）。 */
    void insertLatexSnippet(const QString& snippet);

    /** 视图位置命中的节点 stableId。 */
    QString nodeIdAtViewPos(int viewPos) const;

    /** 高亮指定节点；传空 id 清除高亮。 */
    /** 在纸张页查找文本并选中；未找到返回 false。 */
    bool findText(const QString& text, bool backward = false);

    void highlightNode(const QString& nodeId);
    void handleHover(const QPoint& viewportPos);
    void endHover();

signals:
    void viewActivated();
    void editRequested(const QString& nodeId, QPoint globalPos);
    void insertRequested(const QString& nodeId, QPoint globalPos);
    void nodeSelected(const QString& nodeId);
    /** 光标所在节点变化（含空 id），用于状态栏常驻能力提示。 */
    void cursorNodeChanged(const QString& nodeId);
    /** 右键「在源码中显示」请求：参数为节点源码起点。 */
    void showInSourceRequested(int sourceOffset);
    void messageRequested(const QString& message);
    /** 原位直接编辑成功，主窗口据此同步源码视图并标脏。 */
    void sourceEdited(int sourcePos = -1);
    /** 悬停到 \cite 节点：参数为源码 offset，可复用源码视图的卡片逻辑。 */
    void citationHover(int sourceOffset, QPoint globalPos);
    void citationHoverEnd();
    /** Word 式右键菜单委托给主窗口的现有命令。 */
    void undoRequested();
    void redoRequested();
    void insertTableRequested();
    void insertImageRequested();
    void insertCitationRequested();

protected:
    bool event(QEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void contextMenuEvent(QContextMenuEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void inputMethodEvent(QInputMethodEvent* e) override;

private slots:
    /** QTextDocument 内容变化：把可视文本改动翻译回源码。 */
    void onContentsChanged(int position, int charsRemoved, int charsAdded);

private:
    /** 对比 QTextDocument 当前文本与投影，增量回写 canonical 源码。 */
    void syncDocumentToSource();
    void emitCursorNodeIfChanged();
    void applySpellCheckMarks();
    /** 在 keyPress/ShortcutOverride 中直接处理 Office 式格式快捷键。 */
    bool handleFormatShortcut(QKeyEvent* e);
    /** 计算视图 position 对应的源码区间；protected 节点返回 false。 */
    bool mapViewRangeToSource(int viewPos, int viewLen,
                              int* srcPos, int* srcRemoved) const;
    /** Word 式右键菜单。 */
    void showWordContextMenu(const QPoint& viewportPos, const QPoint& globalPos);
    void copySelectionToClipboard(bool cut);
    void pasteClipboardText();
    bool selectedSourceRange(int* srcPos, int* srcLen) const;
    /** 若图表被误插入标题参数，自动把标题文字与图表拆开并回写源码。 */
    bool repairMisplacedHeadingBlocks();

    DocumentModel* m_model = nullptr;
    bool m_rendering = false;
    bool m_applying = false;
    bool m_repairing = false;
    bool m_imeComposing = false;   // 输入法预编辑中：暂停回写，避免重渲染打断组字

    // 视图位置（对象算 1 字符）↔ 投影位置（占位折叠前）
    QHash<int, int> m_viewToProj;
    QVector<int> m_projToView;

    class LatexFragmentObject* m_fragmentObject = nullptr;
    QString m_hoverNodeId;
    QString m_cursorNodeId;
    double m_lineHeight = 1.6;
    int m_paragraphBottomPx = 4;
    int m_firstLineIndentChars = 2;
    QString m_resourceDirectory;
    QHash<QString, QString> m_citationLabels;
    bool m_spellCheckEnabled = false;
};

} // namespace paper
