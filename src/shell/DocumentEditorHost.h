#pragma once

#include <QObject>
#include <QPoint>
#include <QString>

class QStackedWidget;
class QWidget;

namespace paper {

struct AppConfig;
class BiProjectionController;
class DocumentModel;
class LatexModeShell;
class RibbonBar;
class SourceEditor;
class VisualEditor;
class WordModeShell;

namespace task {
class DocumentSession;
}

/**
 * 单文档编辑器宿主：一个任务文档对应一套独立的源码编辑器、可视化编辑器、
 * LaTeX/Word 外壳。任务切换时替换中央 Shell，编辑状态互不干扰。
 *
 * 数据真相仍由 DocumentSession 持有的 DocumentModel 提供；宿主只负责 UI 实例。
 */
class DocumentEditorHost : public QObject {
    Q_OBJECT

public:
    DocumentEditorHost(DocumentModel* model, BiProjectionController* controller,
                       QWidget* parent = nullptr);
    explicit DocumentEditorHost(task::DocumentSession* session,
                                QWidget* parent = nullptr);
    ~DocumentEditorHost() override;

    QWidget* rootWidget() const { return m_root; }
    SourceEditor* sourceEditor() const { return m_sourceEditor; }
    VisualEditor* visualEditor() const { return m_visualEditor; }
    LatexModeShell* latexShell() const { return m_latexShell; }
    WordModeShell* wordShell() const { return m_wordShell; }
    DocumentModel* model() const { return m_model; }
    BiProjectionController* controller() const { return m_controller; }
    task::DocumentSession* session() const { return m_session; }

    void setMode(int mode);
    int mode() const;

    /** 共享 Ribbon 挂载到当前 Shell；切换文档时由 MainWindow 调用。 */
    void attachRibbon(RibbonBar* ribbon);

    void applyConfig(const AppConfig& config);
    void saveLayout(AppConfig& config) const;

Q_SIGNALS:
    void modeChanged(int mode);
    void sourceChanged(int cursorPos);
    void viewActivated();
    void visualSourceEdited(int sourcePos);
    void nodeSelected(const QString& nodeId);
    void messageRequested(const QString& message);
    void showInSourceRequested(int sourceOffset);
    void citationHover(int sourceOffset, QPoint globalPos);
    void citationHoverEnd();
    void editRequested(const QString& nodeId, QPoint globalPos);
    void insertRequested(const QString& nodeId, QPoint globalPos);
    void undoRequested();
    void redoRequested();
    void insertTableRequested();
    void insertImageRequested();
    void insertCitationRequested();

private:
    void build(QWidget* parent);
    void onSourceChanged(int cursorPos);
    void onVisualSourceEdited(int sourcePos);

    QWidget* m_root = nullptr;
    QStackedWidget* m_shellStack = nullptr;
    SourceEditor* m_sourceEditor = nullptr;
    VisualEditor* m_visualEditor = nullptr;
    LatexModeShell* m_latexShell = nullptr;
    WordModeShell* m_wordShell = nullptr;
    DocumentModel* m_model = nullptr;
    BiProjectionController* m_controller = nullptr;
    task::DocumentSession* m_session = nullptr;
    int m_mode = 0;
    bool m_syncing = false;
};

} // namespace paper
