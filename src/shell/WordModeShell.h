#pragma once

#include "IUiShell.h"

class QAction;
class QLabel;
class QLineEdit;
class QMenuBar;
class QSplitter;
class QStackedWidget;
class QStatusBar;
class QToolBar;
class QVBoxLayout;
class QWidget;

namespace paper {

class ChapterOutline;
class FindReplaceBar;
class PageCanvasHost;
class PaperPageWidget;
class RibbonBar;
class VisualEditor;

/**
 * Word 外壳：Ribbon 六页签 + A4 纸张 + 左侧章节导航 + 真实状态栏。
 * 一套独立 UI 容器；源码编辑器不属于本壳。
 */
class WordModeShell : public IUiShell {
public:
    explicit WordModeShell(VisualEditor* editor, RibbonBar* ribbon,
                           QWidget* parent = nullptr);
    ~WordModeShell() override;

    QWidget* rootWidget() override { return m_root; }
    const QWidget* rootWidget() const override { return m_root; }
    QString id() const override { return QStringLiteral("word"); }
    QString displayName() const override { return QStringLiteral("Word 模式"); }

    void onActivated() override;
    void onDeactivated() override;
    void saveLayout(AppConfig& config) const override;
    void restoreLayout(const AppConfig& config) override;

    RibbonBar* ribbonBar() const { return m_ribbon; }
    ChapterOutline* outline() const { return m_outline; }
    PaperPageWidget* paperPage() const { return m_paper; }
    VisualEditor* editor() const { return m_editor; }
    QStatusBar* statusBar() const { return m_status; }
    FindReplaceBar* findReplaceBar() const { return m_findReplace; }
    QMenuBar* menuBar() const { return m_menuBar; }
    QToolBar* toolBar() const { return m_toolBar; }
    PageCanvasHost* pageCanvas() const { return m_pageCanvas; }

    /** 共享 Ribbon 的挂载/卸载：多文档 Shell 切换时由主窗口调用。 */
    void attachRibbon(RibbonBar* ribbon);
    void detachRibbon();

    /** 在「连续编辑纸张」与「逐页分页画布」之间切换。 */
    void setPagedCanvasVisible(bool visible);
    bool pagedCanvasVisible() const;

    void setStatusText(const QString& text, int timeout = 0);
    void setWordCount(int words, int pages);
    /** 常驻节点能力提示，避免被临时 status 消息覆盖。 */
    void setNodeHint(const QString& text);

private:
    QWidget* m_root = nullptr;
    QMenuBar* m_menuBar = nullptr;
    QToolBar* m_toolBar = nullptr;
    QAction* m_actPagedCanvas = nullptr;
    RibbonBar* m_ribbon = nullptr;
    QWidget* m_ribbonHost = nullptr;
    QVBoxLayout* m_ribbonHostLayout = nullptr;
    QSplitter* m_splitter = nullptr;
    QStackedWidget* m_paperStack = nullptr;
    ChapterOutline* m_outline = nullptr;
    PaperPageWidget* m_paper = nullptr;
    PageCanvasHost* m_pageCanvas = nullptr;
    VisualEditor* m_editor = nullptr;
    QStatusBar* m_status = nullptr;
    QLabel* m_nodeHintLabel = nullptr;
    QLabel* m_wordCountLabel = nullptr;
    QLineEdit* m_outlineFilter = nullptr;
    FindReplaceBar* m_findReplace = nullptr;
};

} // namespace paper
