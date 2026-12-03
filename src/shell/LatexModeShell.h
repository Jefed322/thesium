#pragma once

#include "IUiShell.h"

class QMenuBar;
class QSplitter;
class QStatusBar;
class QWidget;
class QLineEdit;
class QToolBar;

namespace paper {

class ChapterOutline;
class CompileLogPanel;
class SourceEditor;

/**
 * LaTeX IDE 外壳：左侧章节大纲 / 中间源码 / 底部编译日志与错误列表，
 * 右侧文献/PDF dock 由 MainWindow 共享挂载。无纸张页，与 Word 壳完全分离。
 */
class LatexModeShell : public IUiShell {
public:
    explicit LatexModeShell(SourceEditor* editor, QWidget* parent = nullptr);

    QWidget* rootWidget() override { return m_root; }
    const QWidget* rootWidget() const override { return m_root; }
    QString id() const override { return QStringLiteral("latex"); }
    QString displayName() const override { return QStringLiteral("LaTeX 模式"); }

    void onActivated() override;
    void onDeactivated() override;
    void saveLayout(AppConfig& config) const override;
    void restoreLayout(const AppConfig& config) override;

    SourceEditor* editor() const { return m_editor; }
    ChapterOutline* outline() const { return m_outline; }
    CompileLogPanel* logPanel() const { return m_log; }
    QMenuBar* menuBar() const { return m_menuBar; }
    QToolBar* toolBar() const { return m_toolBar; }
    QStatusBar* statusBar() const { return m_status; }
    QLineEdit* findBar() const { return m_findBar; }

    /** 把单个 PdfPreview 实例挂载到源码右侧；卸载时由调用方 reparent。 */
    void setPdfPane(QWidget* pdfPane);
    QWidget* pdfPane() const { return m_pdfPane; }
    QSplitter* paneSplitter() const { return m_paneSplitter; }

    void setStatusText(const QString& text, int timeout = 0);
    void setFindBarVisible(bool visible);
    bool findBarVisible() const;

private:
    QWidget* m_root = nullptr;
    QMenuBar* m_menuBar = nullptr;
    QToolBar* m_toolBar = nullptr;
    QSplitter* m_outerSplitter = nullptr;  // 大纲:编辑区
    QSplitter* m_editSplitter = nullptr;   // (源码:PDF):日志
    QSplitter* m_paneSplitter = nullptr;   // 源码:PDF（v5.6 三栏）
    QWidget* m_pdfPane = nullptr;          // 由 MainWindow 挂载的 PdfPreview
    ChapterOutline* m_outline = nullptr;
    SourceEditor* m_editor = nullptr;
    CompileLogPanel* m_log = nullptr;
    QWidget* m_findHost = nullptr;
    QLineEdit* m_findBar = nullptr;
    QLineEdit* m_outlineFilter = nullptr;
    QStatusBar* m_status = nullptr;
};

} // namespace paper
