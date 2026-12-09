#pragma once

#include <QMainWindow>
#include <QFutureWatcher>
#include <QProgressDialog>

#include <atomic>
#include <memory>
#include <QList>
#include <QMap>
#include <QPair>
#include <QPoint>
#include <QSet>
#include <QStringList>

#include "DocumentModel.h"
#include "BiProjectionController.h"
#include "LocalLibrary.h"
#include "CompileService.h"
#include "SyncTexParser.h"
#include "AppSettings.h"
#include "SessionStore.h"
#include "VersionStore.h"
#include "LibraryManager.h"
#include "SyncManager.h"
#include "LocalSyncProvider.h"
#include "Collaboration.h"
#include "CrdtDocument.h"
#include "UpdateChecker.h"
#include "IUiShell.h"
#include "ModeHost.h"

class QCloseEvent;
class QDockWidget;
class QTabWidget;
class QLabel;
class QAction;
class QActionGroup;
class QComboBox;
class QMenu;
class QToolButton;
class QSplitter;
class QTimer;
class QToolBar;

namespace paper {
class SourceEditor;
class VisualEditor;
class BibliographyPanel;
class PdfPreview;
class RibbonBar;
class PaperPageWidget;
class LatexModeShell;
class WordModeShell;
class ChapterOutline;
class CompileLogPanel;
class WelcomePage;
class SourcePdfSyncController;
class DocumentEditorHost;
class TaskBoardWidget;
class WorkspaceWidget;
class WordRenderService;
class LibreOfficeRenderService;
namespace task {
class TaskStore;
class SessionRegistry;
}
namespace sync {
class HttpCollaborationProvider;
class WebSocketCollaborationProvider;
}
}

/** 主窗口：MVP——双模式编辑 + 文献面板 + 编译 + PDF 预览闭环。 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    /**
     * @param initialFile 命令行 / 文件关联传入的 .tex 路径；为空时载入演示文档。
     *
     * 6.1.2：文档在构造期就完成加载，窗口几何在此之前已经确定，
     * 因此不会再出现「先 show 出 160×28 再加载文档」的塌陷。
     */
    explicit MainWindow(const QString& initialFile = QString(), QWidget* parent = nullptr);
    ~MainWindow() override;

    /** 运行时打开外部文件（可再次调用）。 */
    void openExternalFile(const QString& path);

    /** 当前视图模式：0 = 代码模式，1 = 排版模式。唯一状态源 m_lastMode。 */
    int viewMode() const;

private slots:
    void onSourceTextChanged(int cursorPos);
    void onViewActivated();
    void switchToSourceMode();
    void switchToVisualMode();
    void onOpenFile();
    void onNewDocument();
    void onCloseDocument();
    void onExportPdfCopy();
    void onPrintPdf();
    void onResetLayout();
    void onFocusWriting();
    void onSaveFile();
    void onUndo();
    void onRedo();
    void updateModeLabel();
    void onCompile();
    void onCompileFinished();
    void onCitationKeysRequested(const QStringList& keys);
    void onHealthCheck();
    void onCheckLinksExplicit();
    void onPdfLocationRequested(int line, int column);
    void onCitationHover(int offset, QPoint globalPos);
    void onCitationHoverEnd();
    void onFixCitations();
    void onRefreshCitationFormat(const QString& styleId);
    void onSettings();
    void onEngineSettings();
    void onStopCompile();
    void onShowCompileLog();
    void onCleanBuildDir();
    void onImportCenter();
    void onExportCenter();
    void onFindDuplicates();
    void onStyleManager();
    void onFullTextRequested();
    void onImportPdfFolder();
    void onSymbolPanel();
    void onCommandWizard();
    void onKeymap();
    void onVisualEditRequested(const QString& nodeId, QPoint globalPos);
    void onVisualInsertRequested(const QString& nodeId, QPoint globalPos);
    void onVisualNodeSelected(const QString& nodeId);
    void onCursorNodeChanged(const QString& nodeId);
    void onShowNodeInSource(int sourceOffset);
    void onVisualMessage(const QString& message);
    void updateFormatToolbarState();
    void onToggleComparePane();
    void onChangePageMargins();
    void onCompareDocument();
    void onTrackChanges();
    void onFormatColor();
    void onInsertTable();
    void onInsertImage();
    void onVisualInsertCitation();
    void onEditCurrentNode();
    void onInsertCurrentNode();
    void onAutoSave();
    void onSaveVersion();
    void onVersionHistory();
    void onSyncNow();
    void onSyncStateChanged(paper::sync::SyncState state, const QString& message);
    void onCollaborationPoll();
    void onWsOpsReceived(const QVector<paper::CrdtOperation>& ops, qint64 seq, const QString& fromUserId);
    void onWsPresenceReceived(const QVector<paper::sync::Presence>& presence);
    void onWsSnapshotReceived(const QString& text, qint64 seq);
    void onWsConnected();
    void onWsDisconnected(const QString& reason);
    void onWsError(const QString& message);
    void onWsAck(qint64 seq);
    void onWsBaselineUpdated(qint64 seq);
    void onWsSnapshotRejected(qint64 latestSeq);
    void onCheckUpdate();
    void onUpdateChecked();
    void onUpdateDownloaded();
    void onOutlineActivated(const QString& nodeId, int sourceOffset);
    void onCompileErrorActivated(int userLine);
    void onFindTextChanged(const QString& text);
    void onShowInSource();
    void onVisualFindRequested(const QString& text, bool backward);
    void onVisualReplaceRequested(const QString& find, const QString& replacement);
    void onVisualReplaceAllRequested(const QString& find, const QString& replacement);
    void onInsertCrossRef();
    void onEditImageSize();
    void onExportDocx();
    void onImportDocx();
    void onTemplateStyle();
    void onExportSubmission();
    void onCollaborationPanel();
    void onFidelityCheck();
    void onFidelityFinished(bool ok, const QString& error);
    void onToggleTriPane(bool on);
    void onToggleTaskWorkbench(bool on);
    void onTaskStatusChanged(int taskId, const QString& status);
    void onTaskOpenDocuments(const QStringList& paths);
    void onWorkspaceDocumentActivated(const QString& docId);

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    void createActions();
    void createLayout();
    /** 编辑菜单的标准剪贴板动作：作用于当前聚焦的编辑控件。 */
    void addClipboardActions(QMenu* menu);
    /** 当前应接收剪贴板/查找命令的编辑控件（代码模式或排版模式）。 */
    QWidget* activeTextTarget() const;
    void saveWindowLayout();
    void restoreWindowLayout();
    void openSettings(int tab);
    void setViewMode(int mode, bool force = false);
    /** 按钮 checked 状态永远由 m_lastMode 派生，避免与真实外壳分叉。 */
    void syncModeActions();
    /** 自愈：中央控件不是当前模式的外壳时强制切回（P1-9）。 */
    void ensureShellMatchesMode();
    /** 编译阶段进度：由工作线程通过 QueuedConnection 投递到 GUI 线程。 */
    void updateCompileProgress(const paper::CompileProgress& progress);
    void applyLayoutFromConfig();
    void captureLayoutToConfig();
    void syncSidePanelActions();
    void syncFromSource();
    void setupLibrary();
    void ensureSeedEntries();
    /** 非模态引用健康检查；返回 true 表示存在断链。 */
    bool checkHealthQuiet();
    void updateErrorMarks();
    void setStatus(const QString& text);
    void applyConfig();
    void activateSideTab(QWidget* widget);
    void applyLibraryScope();
    void applySyncConfig();
    void applyCollaborationConfig();
    void publishLocalCrdtChange();
    void applyRemoteDocument(const QString& source, const QString& reason);
    QString collaborationDocId() const;
    bool openFileQuiet(const QString& path);
    /** 恢复上次会话；返回 true 表示确实打开了一个文档。 */
    bool restoreSession();
    void updateRecentMenu();
    void markDirty();
    /** 撤销/重做后按磁盘内容重算脏标记，清除假星号。 */
    void syncDirtyFromSource();
    void applyPdfPanePlacement();
    void ensureTaskWorkbench();
    void refreshTaskWorkbench();
    void activateDocumentSession(int docId);
    void showDocumentHost(paper::DocumentEditorHost* host);
    void connectDocumentHost(paper::DocumentEditorHost* host, int docId);
    paper::DocumentModel* activeModel() const;
    paper::BiProjectionController* activeController() const;
    void mirrorActiveToGlobal();
    void updateTitle();
    paper::DocumentSnapshot currentSnapshot() const;
    void saveSessionState();
    void maybeUploadCollabSnapshot();

    QString resolveTectonicPath() const;
    /**
     * 当前引擎档案实际要用的可执行文件（6.1.5）。
     * 顺序：配置路径 → 内置/探测到的路径 → PATH 查找；找不到时返回空串。
     */
    QString resolveEngineExecutable() const;
    QString buildWorkDir() const;
    void refreshOutlines();
    /** 统一刷新导航与格式状态；在源码变更后调用。 */
    void refreshAllPanels();
    void syncStatusPrefix(const QString& text);
    QString resolvePandocPath() const;

    // ---- 6.1.4 首启引导页与引擎自检 ----
    /** 把开始页放到中央区域（不销毁当前外壳）。 */
    void showWelcomePage();
    /** 从开始页回到编辑器外壳；不在开始页时无操作。 */
    void hideWelcomePage();
    bool welcomeEnabled() const;
    /** 载入内置示例论文（开始页的「查看示例」）。 */
    void loadSampleDocument();
    /** 打开引擎自检窗口；配置被修复时立即生效。 */
    void openEngineCheck();
    /** 开始页上的一行引擎状态（只做轻量检测，不联网）。 */
    void refreshWelcomeEngineStatus();

    paper::DocumentModel m_model;
    paper::BiProjectionController m_controller;
    paper::AppConfig m_config;
    PaperStudio::Bib::LocalLibrary m_library;
    PaperStudio::Bib::LibraryManager m_libraryManager;
    paper::SessionStore m_sessions;
    paper::VersionStore m_versions;
    paper::sync::SyncManager m_syncManager;
    paper::sync::SyncProvider* m_syncProvider = nullptr;  // 在 applySyncConfig 中按配置重建
    paper::sync::HttpCollaborationProvider* m_collabProvider = nullptr;
    paper::sync::WebSocketCollaborationProvider* m_wsCollab = nullptr;  // v5.0 实时通道
    paper::CrdtDocument* m_crdt = nullptr;
    QString m_collabSiteId;
    QString m_lastCollabText;
    qint64 m_collabSeq = 0;
    int m_opsSinceSnapshot = 0;
    qint64 m_lastSnapshotAtMs = 0;
    bool m_applyingRemote = false;
    paper::SyncTexParser m_synctex;

    paper::SourceEditor* m_sourceEditor = nullptr;
    paper::VisualEditor* m_visualEditor = nullptr;
    paper::PaperPageWidget* m_paperPage = nullptr;
    paper::BibliographyPanel* m_bibPanel = nullptr;
    QWidget* m_symbolPanelHost = nullptr;
    paper::PdfPreview* m_pdfPreview = nullptr;
    QDockWidget* m_sideDock = nullptr;
    QTabWidget* m_sideTabs = nullptr;

    QFutureWatcher<paper::CompileResult>* m_compileWatcher = nullptr;
    /** 首次编译可能下载数 GB 宏包：用模态进度条呈现阶段并可取消（P2-12）。 */
    QProgressDialog* m_compileProgress = nullptr;
    std::shared_ptr<std::atomic_bool> m_compileCancel;
    QSet<int> m_compileErrorLines;
    QSet<int> m_citeErrorLines;
    QStringList m_lastMissingDetails;
    QMap<QString, QList<int>> m_lastMissingMap;
    int m_lineOffset = 0;

    QLabel* m_statusLabel = nullptr;
    QLabel* m_syncLabel = nullptr;
    QMenu* m_recentMenu = nullptr;
    QTimer* m_autoSaveTimer = nullptr;
    QTimer* m_collabTimer = nullptr;
    QFutureWatcher<QPair<paper::update::UpdateInfo, QString>>* m_updateWatcher = nullptr;
    QFutureWatcher<paper::update::DownloadResult>* m_downloadWatcher = nullptr;
    QString m_lastUpdateError;
    QAction* m_actSource = nullptr;
    QAction* m_actVisual = nullptr;
    QAction* m_actToggleCompare = nullptr;
    QAction* m_actTriPane = nullptr;
    QAction* m_actTaskWorkbench = nullptr;
    QActionGroup* m_viewModeGroup = nullptr;
    QAction* m_actCompile = nullptr;
    QAction* m_actBibliography = nullptr;
    QAction* m_actPdf = nullptr;
    QAction* m_actNew = nullptr;
    QAction* m_actResetLayout = nullptr;
    QAction* m_actCheckUpdate = nullptr;
    paper::RibbonBar* m_ribbonBar = nullptr;
    QToolBar* m_ribbonToolBar = nullptr;
    QAction* m_actRuler = nullptr;
    QAction* m_actPageMargins = nullptr;
    QString m_lastCompilePdf;
    QString m_lastCompileLog;
    QSplitter* m_splitter = nullptr;
    paper::SourcePdfSyncController* m_sourcePdfSync = nullptr;
    QDockWidget* m_taskDock = nullptr;
    paper::TaskBoardWidget* m_taskBoard = nullptr;
    paper::WorkspaceWidget* m_workspace = nullptr;
    paper::task::TaskStore* m_taskStore = nullptr;
    paper::task::SessionRegistry* m_sessionRegistry = nullptr;
    QHash<int, paper::DocumentEditorHost*> m_docHosts;
    paper::DocumentEditorHost* m_activeDocHost = nullptr;
    paper::SourceEditor* m_primarySourceEditor = nullptr;
    paper::VisualEditor* m_primaryVisualEditor = nullptr;
    paper::LatexModeShell* m_primaryLatexShell = nullptr;
    paper::WordModeShell* m_primaryWordShell = nullptr;
    paper::WordRenderService* m_wordRender = nullptr;
    paper::LibreOfficeRenderService* m_libreOfficeRender = nullptr;
    QString m_pendingFidelityPdf;
    QTimer* m_layoutSaveTimer = nullptr;
    QList<int> m_userEditorSizes = {1, 1}; // 用户拖拽出的源码/对照比例
    int m_lastMode = 0;                     // 0 LaTeX 壳 / 1 Word 壳

    // v5.3 双 Shell
    paper::ModeHost* m_modeHost = nullptr;
    paper::LatexModeShell* m_latexShell = nullptr;
    paper::WordModeShell* m_wordShell = nullptr;
    paper::WelcomePage* m_welcomePage = nullptr;  // 6.1.4 首启引导页
    bool m_sideDockBeforeWelcome = true;           // 开始页期间临时收起侧栏
    bool m_taskDockBeforeWelcome = false;
    QString m_lastStatusText;

    QString m_currentFile;
    QString m_tectonicPath;
    int m_compileTimeoutMs = 300000;
    bool m_syncing = false;
    bool m_dirty = false;
};
