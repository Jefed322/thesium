#include "MainWindow.h"

#include <QInputDialog>
#include "AppPaths.h"
#include "RevisionCodec.h"
#include "editor/SourceEditor.h"
#include "editor/VisualEditor.h"
#include "ui/BibliographyPanel.h"
#include "ui/BibToolsDialog.h"
#include "ui/CitationCard.h"
#include "ui/CitationFixDialog.h"
#include "ui/NodeEditDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"
#include "ui/VersionHistoryDialog.h"
#include "ui/TemplateStyleDialog.h"
#include "ui/CollaborationPanelDialog.h"
#include "StructureConverter.h"
#include "PandocConverter.h"
#include "DocxImportPipeline.h"
#include "LossReport.h"
#include "shell/ChapterOutline.h"
#include "shell/CompileLogPanel.h"
#include "shell/LatexModeShell.h"
#include "shell/WordModeShell.h"
#include "shell/SourcePdfSyncController.h"
#include "shell/DocumentEditorHost.h"
#include "TaskStore.h"
#include "SessionRegistry.h"
#include "TaskBoardWidget.h"
#include "WorkspaceWidget.h"
#include "CompileCache.h"
#include "ui/RibbonBar.h"
#include "ui/PaperPageWidget.h"
#include "sync/WebDAVSyncProvider.h"
#include "sync/S3SyncProvider.h"
#include "sync/HttpCollaborationProvider.h"
#include "sync/WebSocketCollaborationProvider.h"
#include "update/UpdateChecker.h"
#include "preview/PdfPreview.h"
#include "compile/CompileSession.h"
#include "CitationService.h"
#include "CitationFormatter.h"
#include "SeedLibrary.h"
#include "FindReplaceBar.h"
#include "CrossRefDialog.h"
#include "TextStatistics.h"
#include "TableCellDialog.h"
#include "TableAst.h"
#include "TableCanvasWidget.h"
#include "FormulaEditorDialog.h"
#include "RevisionDialog.h"
#include "BibParser.h"
#include "FormatCommands.h"
#include "RenderTier.h"
#include "WordRenderService.h"
#include "LibreOfficeRenderService.h"
#include "SubmissionPackager.h"
#include "ImportCenterDialog.h"
#include "ExportCenterDialog.h"
#include "DuplicateDialog.h"
#include "StyleManagerDialog.h"
#include "SymbolPanel.h"
#include "CommandWizardDialog.h"
#include "KeymapDialog.h"
#include "ImportFilter.h"
#include "PdfTextIndex.h"
#include "FullTextLocator.h"
#include "EngineProfile.h"
#include "EngineCheck.h"
#include "ui/WelcomePage.h"
#include "ui/EngineCheckDialog.h"

#include <QAction>
#include <QCheckBox>
#include <QActionGroup>
#include <QIcon>
#include <QSize>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QColor>
#include <QDesktopServices>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QApplication>
#include <QClipboard>
#include <QLineEdit>
#include <QPainter>
#include <QPdfDocument>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QTextEdit>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QInputDialog>
#include <QFutureWatcher>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QRegularExpression>
#include <QMenu>
#include <QSplitter>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSettings>
#include <QUrl>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTabWidget>
#include <QUuid>
#include <QTextCursor>
#include <QTextStream>
#include <QTime>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>

#include "sync/SyncProvider.h"
#include <QtConcurrent/QtConcurrentRun>

namespace {

void appendStatus(QString* target, const QString& message) {
    if (target->isEmpty()) *target = message;
    else *target += QStringLiteral("　|　") + message;
}

} // namespace

MainWindow::MainWindow(const QString& initialFile, QWidget* parent)
    : QMainWindow(parent),
      m_controller(&m_model),
      m_config(paper::AppConfig::load()),
      m_library(m_config.libraryPath.isEmpty() ? paper::AppConfig::defaultLibraryPath()
                                               : m_config.libraryPath),
      m_libraryManager(m_library.bibPath(), paper::AppConfig::defaultCachePath()) {
    // 6.1.2：标题栏显示完整三段版本号（此前 section('.',0,1) 会截断成 “v6.1”）。
    setWindowTitle(QStringLiteral("Thesium %1 · 论文编辑器")
                       .arg(QCoreApplication::applicationVersion()));
    {
        QIcon appIcon;
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-16.png"), QSize(16, 16));
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-32.png"), QSize(32, 32));
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-48.png"), QSize(48, 48));
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-64.png"), QSize(64, 64));
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-128.png"), QSize(128, 128));
        appIcon.addFile(QStringLiteral(":/icons/paperstudio-256.png"), QSize(256, 256));
        setWindowIcon(appIcon);
    }
    resize(1440, 900);
    // 6.1.2（P1-7）：给主窗口一个硬性下限。此前窗口可能被几何恢复或布局挤压到
    // 160×28，客户区为 0，用户既看不到内容也无法拖动恢复。
    setMinimumSize(960, 640);
    setDockNestingEnabled(true);

    setupLibrary();
    createActions();
    createLayout();

    m_autoSaveTimer = new QTimer(this);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MainWindow::onAutoSave);

    connect(&m_controller, &paper::BiProjectionController::projectionChanged,
            this, [this](const paper::Projection&) {
                if (!m_syncing) m_visualEditor->renderProjection();
                refreshOutlines();
            });
    connect(&m_controller, &paper::BiProjectionController::modeChanged,
            this, &MainWindow::updateModeLabel);

    m_sourceEditor->setModel(&m_model);
    m_visualEditor->setModel(&m_model);
    m_bibPanel->refreshLocal();
    applyConfig();
    applyLayoutFromConfig();

    connect(m_bibPanel, &paper::BibliographyPanel::citationKeysRequested,
            this, &MainWindow::onCitationKeysRequested);
    connect(m_bibPanel, &paper::BibliographyPanel::healthCheckRequested,
            this, &MainWindow::onCheckLinksExplicit);
    connect(m_bibPanel, &paper::BibliographyPanel::fixCitationsRequested,
            this, &MainWindow::onFixCitations);
    connect(m_bibPanel, &paper::BibliographyPanel::citationFormatRefreshRequested,
            this, &MainWindow::onRefreshCitationFormat);
    connect(m_bibPanel, &paper::BibliographyPanel::libraryChanged,
            this, [this]() {
                if (!m_currentFile.isEmpty()) onHealthCheck();
            });
    connect(m_bibPanel, &paper::BibliographyPanel::bibToolsRequested,
            this, [this](int tab) {
                // 预览基于正文源码；先同步编辑器内容，保持「源码唯一真相」。
                if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();
                paper::BibToolsDialog dlg(&m_library, activeModel()->source(),
                                          m_bibPanel->currentStyleId(), tab, this);
                connect(&dlg, &paper::BibToolsDialog::queryAccepted,
                        this, [this](const QStringList& keys, const QString& summary) {
                            m_bibPanel->showQueryResult(keys, summary);
                        });
                connect(&dlg, &paper::BibToolsDialog::libraryMutated,
                        this, [this]() {
                            m_bibPanel->refreshLocal();
                            if (!m_currentFile.isEmpty()) onHealthCheck();
                        });
                connect(&dlg, &paper::BibToolsDialog::smartGroupsChanged,
                        this, [this]() { m_bibPanel->refreshSmartGroups(); });
                dlg.exec();
            });
    connect(m_sourceEditor, &paper::SourceEditor::citationHover,
            this, &MainWindow::onCitationHover);
    connect(m_sourceEditor, &paper::SourceEditor::citationHoverEnd,
            this, &MainWindow::onCitationHoverEnd);
    connect(m_visualEditor, &paper::VisualEditor::citationHover,
            this, &MainWindow::onCitationHover);
    connect(m_visualEditor, &paper::VisualEditor::citationHoverEnd,
            this, &MainWindow::onCitationHoverEnd);
    connect(m_visualEditor, &paper::VisualEditor::editRequested,
            this, &MainWindow::onVisualEditRequested);
    connect(m_visualEditor, &paper::VisualEditor::insertRequested,
            this, &MainWindow::onVisualInsertRequested);
    connect(m_visualEditor, &paper::VisualEditor::undoRequested,
            this, &MainWindow::onUndo);
    connect(m_visualEditor, &paper::VisualEditor::redoRequested,
            this, &MainWindow::onRedo);
    connect(m_visualEditor, &paper::VisualEditor::insertTableRequested,
            this, &MainWindow::onInsertTable);
    connect(m_visualEditor, &paper::VisualEditor::insertImageRequested,
            this, &MainWindow::onInsertImage);
    connect(m_visualEditor, &paper::VisualEditor::insertCitationRequested,
            this, &MainWindow::onVisualInsertCitation);
    connect(m_visualEditor, &paper::VisualEditor::nodeSelected,
            this, &MainWindow::onVisualNodeSelected);
    connect(m_visualEditor, &paper::VisualEditor::cursorNodeChanged,
            this, &MainWindow::onCursorNodeChanged);
    connect(m_visualEditor, &paper::VisualEditor::showInSourceRequested,
            this, &MainWindow::onShowNodeInSource);
    connect(m_visualEditor, &paper::VisualEditor::messageRequested,
            this, &MainWindow::onVisualMessage);
    connect(m_visualEditor, &paper::VisualEditor::sourceEdited,
            this, [this](int sourcePos) {
                m_sourceEditor->setSourceSilently(activeModel()->source());
                if (sourcePos >= 0) {
                    QTextCursor c = m_sourceEditor->textCursor();
                    c.setPosition(qMin(sourcePos, int(activeModel()->source().size())));
                    m_sourceEditor->setTextCursor(c);
                    activeController()->onSourceEdited(sourcePos);
                }
                markDirty();
                onHealthCheck();
                refreshAllPanels();
            });
    connect(m_pdfPreview, &paper::PdfPreview::sourceLocationRequested,
            this, &MainWindow::onPdfLocationRequested);
    connect(&m_syncManager, &paper::sync::SyncManager::stateChanged,
            this, &MainWindow::onSyncStateChanged);
    onSyncStateChanged(m_syncManager.state(), m_syncManager.lastMessage());

    updateModeLabel();

    restoreWindowLayout();
    applyCollaborationConfig();

    // 6.1.4（报告 #14）：不再「启动即塞一篇示例文档」。
    // 命令行 / 文件关联 → 直接打开；否则恢复上次会话；两者都没有 → 开始页四选一。
    if (!initialFile.trimmed().isEmpty()) {
        // 几何与布局已确定，此时加载文档不会影响窗口尺寸。
        openFileQuiet(initialFile);
    } else if (!restoreSession()) {
        if (welcomeEnabled()) showWelcomePage();
        else loadSampleDocument();
    }

    if (m_config.autoUpdateEnabled && !m_config.updateManifestUrl.trimmed().isEmpty()) {
        QSettings settings(paper::apppaths::settingsFile(), QSettings::IniFormat);
        const qint64 lastMs = settings.value(QStringLiteral("update/lastCheckMs"), 0).toLongLong();
        const qint64 intervalMs = qMax(1, m_config.updateCheckHours) * 60LL * 60LL * 1000LL;
        if (QDateTime::currentMSecsSinceEpoch() - lastMs >= intervalMs) {
            QTimer::singleShot(5000, this, &MainWindow::onCheckUpdate);
        }
    }
}

MainWindow::~MainWindow() {
    // 关闭窗口时让后台编译尽快退出，避免进程残留继续下载宏包。
    if (m_compileCancel) m_compileCancel->store(true);
    delete m_collabTimer;
    delete m_collabProvider;
    delete m_crdt;
    delete m_syncProvider;
    delete m_taskStore;
    delete m_sessionRegistry;
    delete m_wordRender;
    delete m_libreOfficeRender;
}

void MainWindow::applyConfig() {
    // v6.1.6：主题即时生效，无需重启
    paper::theme::setMode(static_cast<paper::theme::Mode>(m_config.themeMode));
    m_tectonicPath = m_config.tectonicPath.isEmpty() ? resolveTectonicPath()
                                                     : m_config.tectonicPath;
    m_compileTimeoutMs = qMax(30, m_config.compileTimeoutSec) * 1000;
    if (m_sourceEditor) m_sourceEditor->setLintEnabled(m_config.enableLint);
    m_libraryManager.setMode(m_config.libraryScope == paper::LibraryScopeMode::Global
                                 ? PaperStudio::Bib::LibraryManager::Mode::Global
                                 : PaperStudio::Bib::LibraryManager::Mode::Project);
    if (m_bibPanel) {
        m_bibPanel->setEnabledSources(m_config.enabledSources);
        m_bibPanel->setCacheTtlHours(m_config.cacheTtlHours);
        applyLibraryScope();
    }
    if (m_autoSaveTimer) {
        m_autoSaveTimer->stop();
        if (m_config.autoSaveEnabled) {
            m_autoSaveTimer->start(qMax(10, m_config.autoSaveIntervalSec) * 1000);
        }
    }
    applySyncConfig();
    applyCollaborationConfig();
}

void MainWindow::applySyncConfig() {
    // 配置变更时重建 provider：每种后端共用 SyncProvider 抽象。
    delete m_syncProvider;
    m_syncProvider = nullptr;
    m_syncManager.setProvider(nullptr);

    const QString backend = m_config.syncBackend.trimmed().toLower();
    if (backend == QStringLiteral("webdav")) {
        if (m_config.webdavUrl.trimmed().isEmpty()) {
            setStatus(QStringLiteral("同步未配置：WebDAV URL 为空"));
            return;
        }
        paper::sync::WebDAVConfig cfg;
        cfg.url = m_config.webdavUrl.trimmed();
        cfg.username = m_config.webdavUsername;
        cfg.password = qEnvironmentVariable("PAPERSTUDIO_WEBDAV_PASSWORD",
                                            m_config.webdavPassword);
        cfg.bearerToken = qEnvironmentVariable("PAPERSTUDIO_WEBDAV_TOKEN",
                                               m_config.webdavBearerToken);
        cfg.ignoreSslErrors = m_config.webdavIgnoreSslErrors;
        cfg.timeoutMs = m_config.syncTimeoutMs;
        m_syncProvider = new paper::sync::WebDAVSyncProvider(cfg);
    } else if (backend == QStringLiteral("s3")) {
        if (m_config.s3Endpoint.trimmed().isEmpty() || m_config.s3Bucket.trimmed().isEmpty()) {
            setStatus(QStringLiteral("同步未配置：S3 Endpoint / Bucket 为空"));
            return;
        }
        paper::sync::S3Config cfg;
        cfg.endpoint = m_config.s3Endpoint.trimmed();
        cfg.region = m_config.s3Region.trimmed();
        cfg.bucket = m_config.s3Bucket.trimmed();
        cfg.accessKey = m_config.s3AccessKey;
        cfg.secretKey = qEnvironmentVariable("PAPERSTUDIO_S3_SECRET_KEY",
                                             m_config.s3SecretKey);
        cfg.sessionToken = qEnvironmentVariable("PAPERSTUDIO_S3_SESSION_TOKEN",
                                                m_config.s3SessionToken);
        cfg.prefix = m_config.s3Prefix;
        cfg.usePathStyle = m_config.s3UsePathStyle;
        cfg.ignoreSslErrors = m_config.s3IgnoreSslErrors;
        cfg.timeoutMs = m_config.syncTimeoutMs;
        m_syncProvider = new paper::sync::S3SyncProvider(cfg);
    } else if (!m_config.syncRootDir.isEmpty()) {
        m_syncProvider = new paper::sync::LocalSyncProvider(m_config.syncRootDir);
    }

    if (m_syncProvider) {
        m_syncManager.setProvider(m_syncProvider);
    } else {
        m_syncManager.setProvider(nullptr);  // 内部置为 Idle「同步未配置」
    }
}

void MainWindow::applyCollaborationConfig() {
    delete m_collabTimer;
    m_collabTimer = nullptr;
    delete m_collabProvider;
    m_collabProvider = nullptr;
    delete m_wsCollab;
    m_wsCollab = nullptr;
    delete m_crdt;
    m_crdt = nullptr;
    m_collabSeq = 0;
    m_applyingRemote = false;

    if (!m_config.collaborationEnabled || m_config.collaborationUrl.trimmed().isEmpty()) {
        m_lastCollabText.clear();
        return;
    }

    m_collabSiteId = m_config.collaborationUserId.trimmed();
    if (m_collabSiteId.isEmpty()) m_collabSiteId = QUuid::createUuid().toString(QUuid::WithoutBraces);

    paper::sync::CollaborationConfig cfg;
    cfg.serverUrl = m_config.collaborationUrl.trimmed();
    cfg.token = qEnvironmentVariable("PAPERSTUDIO_COLLAB_TOKEN", m_config.collaborationToken);
    cfg.userId = m_collabSiteId;
    cfg.displayName = m_config.collaborationDisplayName.isEmpty()
                          ? m_collabSiteId : m_config.collaborationDisplayName;
    cfg.color = m_config.collaborationColor;
    cfg.timeoutMs = m_config.syncTimeoutMs;
    cfg.ignoreSslErrors = m_config.collaborationIgnoreSslErrors;

    m_crdt = new paper::CrdtDocument(m_collabSiteId);
    m_crdt->initialize(activeModel()->source());
    m_lastCollabText = activeModel()->source();

    if (m_config.collaborationRealtime) {
        // v5.0：WebSocket 实时通道。ops/presence 由服务端主动推送，轮询仅用于发布光标。
        paper::sync::WebSocketConfig wsConfig;
        wsConfig.serverUrl = cfg.serverUrl;
        wsConfig.token = cfg.token;
        wsConfig.userId = cfg.userId;
        wsConfig.displayName = cfg.displayName;
        wsConfig.color = cfg.color;
        wsConfig.timeoutMs = cfg.timeoutMs;
        wsConfig.ignoreSslErrors = cfg.ignoreSslErrors;
        m_wsCollab = new paper::sync::WebSocketCollaborationProvider(wsConfig, this);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::connected,
                this, &MainWindow::onWsConnected);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::disconnected,
                this, &MainWindow::onWsDisconnected);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::opsReceived,
                this, &MainWindow::onWsOpsReceived);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::presenceReceived,
                this, &MainWindow::onWsPresenceReceived);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::snapshotReceived,
                this, &MainWindow::onWsSnapshotReceived);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::errorOccurred,
                this, &MainWindow::onWsError);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::operationsAcknowledged,
                this, &MainWindow::onWsAck);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::baselineUpdated,
                this, &MainWindow::onWsBaselineUpdated);
        connect(m_wsCollab, &paper::sync::WebSocketCollaborationProvider::snapshotRejected,
                this, &MainWindow::onWsSnapshotRejected);
        m_wsCollab->connectToRoom(collaborationDocId(), m_collabSeq);
        m_lastSnapshotAtMs = QDateTime::currentMSecsSinceEpoch();
    } else {
        // 降级：v4.0 HTTP 轮询通道。
        m_collabProvider = new paper::sync::HttpCollaborationProvider(cfg);
    }

    m_collabTimer = new QTimer(this);
    connect(m_collabTimer, &QTimer::timeout, this, &MainWindow::onCollaborationPoll);
    m_collabTimer->start(qBound(1, m_config.collaborationPollSec, 60) * 1000);
}

QString MainWindow::collaborationDocId() const {
    return m_currentFile.isEmpty() ? QStringLiteral("untitled") : m_currentFile;
}

void MainWindow::publishLocalCrdtChange() {
    if ((!m_collabProvider && !m_wsCollab) || !m_crdt || m_applyingRemote) return;
    const QString current = activeModel()->source();
    if (current == m_lastCollabText) return;

    const QVector<paper::CrdtOperation> ops = m_crdt->diffToOperations(current);
    if (m_crdt->text() != current) {
        m_crdt->applyRemote(ops);  // diffToOperations 只计算；若实现已本地应用则不会进入这里
    }
    m_lastCollabText = current;
    if (ops.isEmpty()) return;

    if (m_wsCollab) {
        m_opsSinceSnapshot += ops.size();
        m_wsCollab->submitOperations(ops);  // 实时推送，无同步返回值
    } else if (m_collabProvider) {
        const qint64 seq = m_collabProvider->submitOperations(collaborationDocId(), ops);
        if (seq > 0) m_collabSeq = qMax(m_collabSeq, seq);
    }
}

void MainWindow::applyRemoteDocument(const QString& source, const QString& reason) {
    if (source == activeModel()->source()) return;
    m_applyingRemote = true;
    activeModel()->replaceAll(source, reason);
    m_sourceEditor->setSourceSilently(source);
    m_visualEditor->renderProjection();
    m_lastCollabText = source;
    m_dirty = true;
    updateTitle();
    onHealthCheck();
    refreshAllPanels();
    m_applyingRemote = false;
}

void MainWindow::onCollaborationPoll() {
    if (!m_crdt || m_applyingRemote) return;
    if (m_wsCollab) {
        // 实时模式：轮询只用于发布本地光标；ops 与 snapshot 由 WS 信号驱动。
        paper::sync::Presence presence;
        presence.userId = m_collabSiteId;
        presence.displayName = m_config.collaborationDisplayName.isEmpty()
                                   ? m_collabSiteId : m_config.collaborationDisplayName;
        presence.color = QColor(m_config.collaborationColor);
        presence.filePath = collaborationDocId();
        const bool sourceMode = activeController()->mode() == paper::EditMode::Source;
        presence.cursorPos = sourceMode ? m_sourceEditor->textCursor().position()
                                        : m_visualEditor->viewCursorToSource();
        presence.anchorPos = presence.cursorPos;
        presence.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
        m_wsCollab->publishPresence(presence);
        maybeUploadCollabSnapshot();
        return;
    }
    if (!m_collabProvider) return;

    paper::sync::Presence presence;
    presence.userId = m_collabSiteId;
    presence.displayName = m_config.collaborationDisplayName.isEmpty()
                               ? m_collabSiteId : m_config.collaborationDisplayName;
    presence.color = QColor(m_config.collaborationColor);
    presence.filePath = collaborationDocId();
    const bool sourceMode = activeController()->mode() == paper::EditMode::Source;
    presence.cursorPos = sourceMode ? m_sourceEditor->textCursor().position()
                                    : m_visualEditor->viewCursorToSource();
    presence.anchorPos = presence.cursorPos;
    presence.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
    m_collabProvider->publishPresence(presence);

    qint64 latest = m_collabSeq;
    const QVector<paper::CrdtOperation> ops =
        m_collabProvider->fetchOperations(collaborationDocId(), m_collabSeq, &latest);
    m_collabSeq = qMax(m_collabSeq, latest);
    if (ops.isEmpty()) return;

    m_crdt->applyRemote(ops);
    const QString merged = m_crdt->text();
    if (merged != activeModel()->source()) {
        applyRemoteDocument(merged, QStringLiteral("remote-collab"));
        setStatus(QStringLiteral("已合并 %1 条远端协作操作").arg(ops.size()));
    }
}

void MainWindow::onWsConnected() {
    setStatus(QStringLiteral("实时协作已连接"));
}

void MainWindow::onWsDisconnected(const QString& reason) {
    setStatus(QStringLiteral("实时协作断开：%1").arg(reason.isEmpty() ? QStringLiteral("未知原因") : reason));
}

void MainWindow::onWsError(const QString& message) {
    setStatus(QStringLiteral("协作错误：%1").arg(message));
}

void MainWindow::onWsSnapshotReceived(const QString& text, qint64 seq) {
    if (m_applyingRemote || !m_crdt) return;
    if (seq <= m_collabSeq) return;  // 快照不比已应用状态新，避免回退
    const bool localUnsynced = !m_lastCollabText.isEmpty()
        && m_lastCollabText != activeModel()->source();
    if (localUnsynced) {
        // 服务端快照会整篇覆盖本地；本地有未同步修改时先保留本地内容，
        // 也不推进基线，避免后续增量操作落在被压缩掉的旧状态上。
        setStatus(QStringLiteral("收到协作快照，但本地有未同步修改，已保留本地内容"));
        return;
    }
    m_collabSeq = qMax(m_collabSeq, seq);
    // 空文档也是合法快照，不能因为 text 为空就跳过应用。
    // 服务端快照作为基线：重置 CRDT 后再应用，避免与本地初始化状态冲突。
    m_crdt->initialize(text);
    applyRemoteDocument(text, QStringLiteral("remote-snapshot"));
    m_opsSinceSnapshot = 0;
    setStatus(QStringLiteral("已同步协作快照（seq %1）").arg(seq));
}

void MainWindow::maybeUploadCollabSnapshot() {
    if (!m_wsCollab || !m_wsCollab->isConnected() || !m_wsCollab->isIdle()) return;
    if (m_opsSinceSnapshot <= 0) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool byCount = m_opsSinceSnapshot >= 50;
    const bool byTime = m_lastSnapshotAtMs > 0 && now - m_lastSnapshotAtMs >= 30000;
    if (!byCount && !byTime) return;
    const QString source = activeModel()->source();
    if (source.isEmpty()) return;
    if (m_wsCollab->uploadSnapshot(source, m_collabSeq)) {
        m_opsSinceSnapshot = 0;
        m_lastSnapshotAtMs = now;
        setStatus(QStringLiteral("已上传协作快照（baseSeq %1）").arg(m_collabSeq));
    }
}

void MainWindow::onWsAck(qint64 seq) {
    m_collabSeq = qMax(m_collabSeq, seq);
}

void MainWindow::onWsBaselineUpdated(qint64 seq) {
    // 其他客户端上传了快照：只推进基线 seq，不覆盖本地文档。
    m_collabSeq = qMax(m_collabSeq, seq);
}

void MainWindow::onWsSnapshotRejected(qint64 latestSeq) {
    Q_UNUSED(latestSeq);
    setStatus(QStringLiteral("协作快照基线已过期，正在重新同步"));
    if (m_wsCollab) {
        m_collabSeq = 0;
        m_opsSinceSnapshot = 0;
        m_wsCollab->resync();
    }
}

void MainWindow::onWsOpsReceived(const QVector<paper::CrdtOperation>& ops, qint64 seq,
                                 const QString& fromUserId) {
    if (!m_crdt || m_applyingRemote || ops.isEmpty()) return;
    if (fromUserId == m_collabSiteId) return;  // 忽略自己广播回来的操作
    m_collabSeq = qMax(m_collabSeq, seq);
    m_crdt->applyRemote(ops);
    const QString merged = m_crdt->text();
    if (merged != activeModel()->source()) {
        applyRemoteDocument(merged, QStringLiteral("remote-collab"));
        setStatus(QStringLiteral("已合并 %1 条远端协作操作").arg(ops.size()));
    }
}

void MainWindow::onWsPresenceReceived(const QVector<paper::sync::Presence>& presence) {
    // 远端光标目前以状态栏提示体现；presence 数据结构已接入，后续可渲染为多选区。
    if (presence.isEmpty()) return;
    QStringList names;
    for (const auto& p : presence) {
        if (p.userId != m_collabSiteId) names << (p.displayName.isEmpty() ? p.userId : p.displayName);
    }
    if (!names.isEmpty()) {
        setStatus(QStringLiteral("在线协作者：%1").arg(names.join(QStringLiteral("、"))));
    }
}

void MainWindow::onSyncStateChanged(paper::sync::SyncState state, const QString& message) {
    if (!m_syncLabel) return;
    QString icon;
    switch (state) {
    case paper::sync::SyncState::Idle: icon = QStringLiteral("○"); break;
    case paper::sync::SyncState::Syncing: icon = QStringLiteral("↻"); break;
    case paper::sync::SyncState::UpToDate: icon = QStringLiteral("●"); break;
    case paper::sync::SyncState::Offline: icon = QStringLiteral("⚠"); break;
    case paper::sync::SyncState::Conflict: icon = QStringLiteral("⚠"); break;
    case paper::sync::SyncState::Error: icon = QStringLiteral("✖"); break;
    }
    m_syncLabel->setText(QStringLiteral("同步：%1 %2").arg(icon, message));
    m_syncLabel->setToolTip(message);
}

void MainWindow::onSyncNow() {
    if (!m_syncManager.enabled() || m_currentFile.isEmpty()) {
        setStatus(QStringLiteral("同步未配置或未打开文件"));
        return;
    }
    const QByteArray content = activeModel()->source().toUtf8();
    const QFileInfo fi(m_currentFile);
    const QString remotePath = fi.fileName();
    qint64 baseRevision = -1;
    if (m_syncProvider) {
        const paper::sync::RemoteFile remote = m_syncProvider->fetch(remotePath);
        if (!remote.path.isEmpty()) baseRevision = remote.revision;
    }
    const paper::sync::SyncResult result =
        m_syncManager.syncDocument(remotePath, content, baseRevision);
    setStatus(result.ok ? QStringLiteral("同步成功：%1").arg(remotePath)
                        : QStringLiteral("同步：%1").arg(result.message));
}

void MainWindow::applyLibraryScope() {
    const PaperStudio::Bib::LibraryScope scope = m_libraryManager.activeScope();
    m_library.setPaths(scope.bibPath, scope.metaPath);
    ensureSeedEntries();
    m_bibPanel->setCachePath(scope.cachePath);
    m_bibPanel->refreshLocal();
    m_bibPanel->setStatus(QStringLiteral("%1 · %2 条")
                              .arg(scope.label)
                              .arg(m_library.all().size()));
    onHealthCheck();
}

void MainWindow::setupLibrary() {
    const PaperStudio::Bib::LibraryState state = m_library.load();
    // 注意：setupLibrary() 在 createLayout() 之前调用，此时 m_bibPanel 尚未创建，
    // 任何面板调用都必须先判空，否则启动即崩溃。
    if (!state.error.isEmpty()) {
        // 读取失败时保留内存现状并明确告知，绝不能让用户以为「库是空的」后覆盖原文件。
        setStatus(QStringLiteral("文献库读取失败：%1").arg(state.error));
        if (m_bibPanel) {
            m_bibPanel->setHealthHint(QStringLiteral("文献库读取失败：%1").arg(state.error));
        }
        return;
    }
    if (!state.issues.isEmpty() && m_bibPanel) {
        // 解析问题不阻塞启动，等待用户在文献面板中处理。
        m_bibPanel->setHealthHint(
            QStringLiteral("文献库有 %1 处解析提示，可在文献面板查看").arg(state.issues.size()));
    }
    ensureSeedEntries();
}

void MainWindow::ensureSeedEntries() {
    if (!m_config.seedDemoEntries) return;
    bool changed = false;
    for (const PaperStudio::Bib::BibEntry& entry :
         PaperStudio::Bib::SeedLibrary::entries()) {
        // 同 key 的用户条目永远优先：只补齐缺失项，绝不覆盖。
        if (m_library.get(entry.key) == nullptr) {
            m_library.add(entry, false);
            changed = true;
        }
    }
    if (changed) m_library.save();
}

QString MainWindow::resolveTectonicPath() const {
    const QString fromEnv = qEnvironmentVariable("PAPERSTUDIO_TECTONIC");
    if (!fromEnv.isEmpty() && QFileInfo::exists(fromEnv)) return fromEnv;

    const QString appDir = QCoreApplication::applicationDirPath();
    // v5.0 跨平台：Windows 打包用 msvc/tectonic.exe；macOS/Linux 统一放 bin/tectonic。
    // 同时保留 PATH 兜底（"tectonic"），让 Homebrew / 系统包管理器安装的版本可用。
#if defined(Q_OS_WIN)
    const QString bundled = QStringLiteral("tools/tectonic/msvc/tectonic.exe");
#else
    const QString bundled = QStringLiteral("tools/tectonic/bin/tectonic");
#endif
    const QStringList candidates = {
        appDir + QStringLiteral("/../../") + bundled,
        appDir + QStringLiteral("/../") + bundled,
        appDir + QStringLiteral("/") + bundled,
        QDir::current().absoluteFilePath(bundled),
#if defined(Q_OS_MACOS)
        QStringLiteral("/opt/homebrew/bin/tectonic"),  // Apple Silicon Homebrew
        QStringLiteral("/usr/local/bin/tectonic"),      // Intel Homebrew
#endif
#if defined(Q_OS_LINUX)
        QStringLiteral("/usr/bin/tectonic"),
        QStringLiteral("/usr/local/bin/tectonic"),
#endif
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) return QFileInfo(candidate).absoluteFilePath();
    }
    return QStringLiteral("tectonic");
}

QString MainWindow::resolveEngineExecutable() const {
    const QString profile = m_config.engineProfile.isEmpty() ? QStringLiteral("tectonic")
                                                             : m_config.engineProfile;
    QString configured = m_config.enginePath.trimmed();
    if (configured.isEmpty() && profile == QStringLiteral("tectonic")) {
        configured = m_tectonicPath;
    }
    if (configured.isEmpty() && profile != QStringLiteral("tectonic")) {
        // 用户没指定路径：先看本机有没有装 TeX 发行版，再退回裸命令名交给 PATH。
        const QList<paper::InstalledEngine> engines =
            paper::EngineProfileResolver::detectInstalledEngines(1200);
        for (const paper::InstalledEngine& engine : engines) {
            if (engine.profileId == profile) return engine.path;
        }
        configured = QStringLiteral("xelatex");
    }
    if (configured.isEmpty()) return QString();

    const QFileInfo info(configured);
    if (info.isAbsolute() || configured.contains(QLatin1Char('/'))
        || configured.contains(QLatin1Char('\\'))) {
        return info.exists() ? info.absoluteFilePath() : QString();
    }
    return QStandardPaths::findExecutable(configured);
}

QString MainWindow::buildWorkDir() const {
    if (!m_currentFile.isEmpty()) {
        return QFileInfo(m_currentFile).absoluteDir()
            .absoluteFilePath(QStringLiteral(".paperstudio-build"));
    }
    return QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .absoluteFilePath(QStringLiteral("paperstudio-scratch"));
}

void MainWindow::createActions() {
    m_actSource = new QAction(QStringLiteral("代码模式"), this);
    m_actSource->setObjectName(QStringLiteral("viewModeSourceAction"));
    m_actSource->setCheckable(true);
    m_actSource->setChecked(true);
    m_actSource->setToolTip(QStringLiteral("直接编辑 LaTeX 源码：公式、命令与导言区最准确"));
    connect(m_actSource, &QAction::triggered, this, [this]() { setViewMode(0); });

    m_actVisual = new QAction(QStringLiteral("排版模式"), this);
    m_actVisual->setObjectName(QStringLiteral("viewModeVisualAction"));
    m_actVisual->setCheckable(true);
    m_actVisual->setToolTip(QStringLiteral("Word 式所见即所得编辑：正文、标题与段落格式"));
    connect(m_actVisual, &QAction::triggered, this, [this]() { setViewMode(1); });

    m_actToggleCompare = new QAction(QStringLiteral("收起/展开排版对照"), this);
    m_actToggleCompare->setCheckable(true);
    m_actToggleCompare->setToolTip(QStringLiteral("在代码模式下收起或展开下方排版对照窗格"));
    connect(m_actToggleCompare, &QAction::triggered, this, &MainWindow::onToggleComparePane);

    m_actTriPane = new QAction(QStringLiteral("源码 + PDF 分屏"), this);
    m_actTriPane->setCheckable(true);
    m_actTriPane->setChecked(m_config.latexTriPaneEnabled);
    m_actTriPane->setToolTip(QStringLiteral("LaTeX 模式下在大纲之外显示源码与 PDF 双栏"));
    connect(m_actTriPane, &QAction::triggered, this, &MainWindow::onToggleTriPane);

    m_actTaskWorkbench = new QAction(QStringLiteral("任务工作台"), this);
    m_actTaskWorkbench->setCheckable(true);
    m_actTaskWorkbench->setToolTip(QStringLiteral("任务看板与多文档工作区"));
    connect(m_actTaskWorkbench, &QAction::triggered, this, &MainWindow::onToggleTaskWorkbench);

    m_viewModeGroup = new QActionGroup(this);
    m_viewModeGroup->setExclusive(true);
    m_viewModeGroup->addAction(m_actSource);
    m_viewModeGroup->addAction(m_actVisual);

    m_actCompile = new QAction(QStringLiteral("编译 PDF"), this);
    m_actCompile->setShortcut(QKeySequence(QStringLiteral("Ctrl+Return")));
    connect(m_actCompile, &QAction::triggered, this, &MainWindow::onCompile);

    m_actBibliography = new QAction(QStringLiteral("文献"), this);
    m_actBibliography->setCheckable(true);
    m_actBibliography->setChecked(true);

    m_actPdf = new QAction(QStringLiteral("PDF 预览"), this);
    m_actPdf->setCheckable(true);
    m_actPdf->setChecked(true);

    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("文件"));
    // 6.1.2：文件菜单此前没有「新建」，新用户想写新论文时第一步就卡住。
    m_actNew = fileMenu->addAction(QStringLiteral("新建"));
    m_actNew->setObjectName(QStringLiteral("fileNewAction"));
    m_actNew->setShortcut(QKeySequence::New);
    m_actNew->setToolTip(QStringLiteral("新建一篇空白论文（Ctrl+N）"));
    connect(m_actNew, &QAction::triggered, this, &MainWindow::onNewDocument);
    QAction* newFromTemplate = fileMenu->addAction(QStringLiteral("从模板新建…"));
    newFromTemplate->setObjectName(QStringLiteral("fileNewFromTemplateAction"));
    connect(newFromTemplate, &QAction::triggered, this, &MainWindow::onTemplateStyle);
    fileMenu->addSeparator();
    QAction* open = fileMenu->addAction(QStringLiteral("打开 .tex…"));
    open->setShortcut(QKeySequence::Open);
    connect(open, &QAction::triggered, this, &MainWindow::onOpenFile);
    m_recentMenu = fileMenu->addMenu(QStringLiteral("最近文件"));
    updateRecentMenu();
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);
    QAction* save = fileMenu->addAction(QStringLiteral("保存"));
    save->setShortcut(QKeySequence::Save);
    connect(save, &QAction::triggered, this, &MainWindow::onSaveFile);
    QAction* saveVersion = fileMenu->addAction(QStringLiteral("保存版本…"));
    saveVersion->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    connect(saveVersion, &QAction::triggered, this, &MainWindow::onSaveVersion);
    QAction* history = fileMenu->addAction(QStringLiteral("版本历史…"));
    connect(history, &QAction::triggered, this, &MainWindow::onVersionHistory);
    fileMenu->addSeparator();
    QAction* importBib = fileMenu->addAction(QStringLiteral("导入 .bib 到本地库…"));
    connect(importBib, &QAction::triggered, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("导入 BibTeX 文件"), QString(),
            QStringLiteral("BibTeX (*.bib);;所有文件 (*.*)"));
        if (path.isEmpty()) return;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            QMessageBox::warning(this, QStringLiteral("导入失败"), f.errorString());
            return;
        }
        const PaperStudio::Bib::ParseResult parsed =
            PaperStudio::Bib::parseBib(QString::fromUtf8(f.readAll()));
        f.close();
        int added = 0;
        int renamed = 0;
        for (const PaperStudio::Bib::BibEntry& e : parsed.entries) {
            const QString action = m_library.add(e).action;
            if (action == QStringLiteral("added")) ++added;
            if (action == QStringLiteral("renamed")) ++renamed;
        }
        QString saveError;
        if (!m_library.saveChecked(&saveError)) {
            setStatus(QStringLiteral("导入已载入内存，但保存失败：%1").arg(saveError));
            return;
        }
        m_bibPanel->refreshLocal();
        setStatus(renamed > 0
                      ? QStringLiteral("导入 %1 条，新增 %2 条，%3 条因引用键冲突已改名")
                            .arg(parsed.entries.size()).arg(added).arg(renamed)
                      : QStringLiteral("导入 %1 条，新增 %2 条").arg(parsed.entries.size()).arg(added));
        onHealthCheck();
    });
    fileMenu->addSeparator();
    QAction* exportDocx = fileMenu->addAction(QStringLiteral("导出为 Word (.docx)…"));
    connect(exportDocx, &QAction::triggered, this, &MainWindow::onExportDocx);
    QAction* importDocx = fileMenu->addAction(QStringLiteral("从 Word 导入 (.docx)…"));
    connect(importDocx, &QAction::triggered, this, &MainWindow::onImportDocx);
    fileMenu->addSeparator();
    QAction* templateStyle = fileMenu->addAction(QStringLiteral("模板库与样式…"));
    connect(templateStyle, &QAction::triggered, this, &MainWindow::onTemplateStyle);
    fileMenu->addSeparator();
    QAction* submission = fileMenu->addAction(QStringLiteral("导出投稿包 (.zip)…"));
    submission->setObjectName(QStringLiteral("exportSubmissionPackage"));
    connect(submission, &QAction::triggered, this, &MainWindow::onExportSubmission);
    fileMenu->addSeparator();
    QAction* importCenter = fileMenu->addAction(QStringLiteral("导入题录中心…"));
    importCenter->setObjectName(QStringLiteral("bibImportCenterAction"));
    connect(importCenter, &QAction::triggered, this, &MainWindow::onImportCenter);
    QAction* exportCenter = fileMenu->addAction(QStringLiteral("导出题录中心…"));
    exportCenter->setObjectName(QStringLiteral("bibExportCenterAction"));
    connect(exportCenter, &QAction::triggered, this, &MainWindow::onExportCenter);
    QAction* importPdfFolder = fileMenu->addAction(QStringLiteral("从 PDF 文件夹导入…"));
    importPdfFolder->setObjectName(QStringLiteral("bibImportPdfFolder"));
    connect(importPdfFolder, &QAction::triggered, this, &MainWindow::onImportPdfFolder);
    fileMenu->addSeparator();
    QAction* exportPdfCopy = fileMenu->addAction(QStringLiteral("导出 PDF 副本…"));
    exportPdfCopy->setObjectName(QStringLiteral("fileExportPdfCopyAction"));
    connect(exportPdfCopy, &QAction::triggered, this, &MainWindow::onExportPdfCopy);
    QAction* printPdf = fileMenu->addAction(QStringLiteral("打印…"));
    printPdf->setObjectName(QStringLiteral("filePrintAction"));
    printPdf->setShortcut(QKeySequence::Print);
    connect(printPdf, &QAction::triggered, this, &MainWindow::onPrintPdf);
    fileMenu->addSeparator();
    QAction* closeDoc = fileMenu->addAction(QStringLiteral("关闭文档"));
    closeDoc->setObjectName(QStringLiteral("fileCloseDocumentAction"));
    closeDoc->setShortcut(QKeySequence::Close);
    connect(closeDoc, &QAction::triggered, this, &MainWindow::onCloseDocument);
    QAction* settingsAction = fileMenu->addAction(QStringLiteral("设置…"));
    settingsAction->setObjectName(QStringLiteral("fileSettingsAction"));
    settingsAction->setShortcut(QKeySequence::Preferences);
    connect(settingsAction, &QAction::triggered, this, &MainWindow::onSettings);
    QAction* quit = fileMenu->addAction(QStringLiteral("退出"));
    quit->setObjectName(QStringLiteral("fileQuitAction"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, this, &QWidget::close);

    QMenu* editMenu = menuBar()->addMenu(QStringLiteral("编辑"));
    QAction* undo = editMenu->addAction(QStringLiteral("撤销"));
    undo->setShortcut(QKeySequence::Undo);
    connect(undo, &QAction::triggered, this, &MainWindow::onUndo);
    QAction* redo = editMenu->addAction(QStringLiteral("重做"));
    redo->setShortcut(QKeySequence::Redo);
    connect(redo, &QAction::triggered, this, &MainWindow::onRedo);
    editMenu->addSeparator();
    // 6.1.2：补齐剪贴板与查找替换。此前只有右键菜单有剪贴板，菜单栏完全没有。
    addClipboardActions(editMenu);
    editMenu->addSeparator();
    QAction* findReplace = editMenu->addAction(QStringLiteral("查找与替换…"));
    findReplace->setObjectName(QStringLiteral("editFindReplaceAction"));
    findReplace->setShortcut(QKeySequence::Find);
    connect(findReplace, &QAction::triggered, this, [this]() {
        if (m_wordShell && m_wordShell->findReplaceBar()) {
            m_wordShell->findReplaceBar()->setVisible(!m_wordShell->findReplaceBar()->isVisible());
            if (m_wordShell->findReplaceBar()->isVisible()) {
                m_wordShell->findReplaceBar()->setFocus();
            }
            return;
        }
        if (m_latexShell) m_latexShell->setFindBarVisible(!m_latexShell->findBarVisible());
    });
    editMenu->addSeparator();
    QAction* symbolPanel = editMenu->addAction(QStringLiteral("符号面板"));
    symbolPanel->setObjectName(QStringLiteral("openSymbolPanel"));
    connect(symbolPanel, &QAction::triggered, this, &MainWindow::onSymbolPanel);
    QAction* commandWizard = editMenu->addAction(QStringLiteral("命令向导…"));
    commandWizard->setObjectName(QStringLiteral("openCommandWizard"));
    connect(commandWizard, &QAction::triggered, this, &MainWindow::onCommandWizard);
    QAction* keymap = editMenu->addAction(QStringLiteral("快捷键与宏…"));
    keymap->setObjectName(QStringLiteral("openKeymap"));
    connect(keymap, &QAction::triggered, this, &MainWindow::onKeymap);

    QMenu* bibMenu = menuBar()->addMenu(QStringLiteral("文献"));
    bibMenu->addAction(m_actBibliography);
    QAction* check = bibMenu->addAction(QStringLiteral("检查引用断链"));
    connect(check, &QAction::triggered, this, &MainWindow::onCheckLinksExplicit);
    QAction* duplicates = bibMenu->addAction(QStringLiteral("查找重复文献…"));
    duplicates->setObjectName(QStringLiteral("findDuplicateEntries"));
    connect(duplicates, &QAction::triggered, this, &MainWindow::onFindDuplicates);
    QAction* styleManager = bibMenu->addAction(QStringLiteral("样式管理…"));
    styleManager->setObjectName(QStringLiteral("openStyleManager"));
    connect(styleManager, &QAction::triggered, this, &MainWindow::onStyleManager);
    QAction* fullText = bibMenu->addAction(QStringLiteral("查找开放全文…"));
    fullText->setObjectName(QStringLiteral("findFullText"));
    connect(fullText, &QAction::triggered, this, &MainWindow::onFullTextRequested);

    QMenu* compileMenu = menuBar()->addMenu(QStringLiteral("编译"));
    compileMenu->addAction(m_actCompile);

    // 第二批：编译菜单此前只有一项，出错后既不能停也不能清，只能关窗口重来。
    QAction* stopCompile = compileMenu->addAction(QStringLiteral("停止编译"));
    stopCompile->setObjectName(QStringLiteral("compileStopAction"));
    stopCompile->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F5")));
    connect(stopCompile, &QAction::triggered, this, &MainWindow::onStopCompile);
    QAction* showLog = compileMenu->addAction(QStringLiteral("显示编译日志"));
    showLog->setObjectName(QStringLiteral("compileShowLogAction"));
    showLog->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+L")));
    connect(showLog, &QAction::triggered, this, &MainWindow::onShowCompileLog);
    compileMenu->addSeparator();
    QAction* cleanBuild = compileMenu->addAction(QStringLiteral("清理构建目录…"));
    cleanBuild->setObjectName(QStringLiteral("compileCleanAction"));
    cleanBuild->setToolTip(QStringLiteral("删除 .paperstudio-build 下的中间文件（含生成的 PDF）"));
    connect(cleanBuild, &QAction::triggered, this, &MainWindow::onCleanBuildDir);
    QAction* engineCheck = compileMenu->addAction(QStringLiteral("引擎自检…"));
    engineCheck->setObjectName(QStringLiteral("compileEngineCheckAction"));
    engineCheck->setToolTip(QStringLiteral("检查引擎、宏包缓存与网络，并一键修复常见问题"));
    connect(engineCheck, &QAction::triggered, this, &MainWindow::openEngineCheck);
    QAction* engineSettings = compileMenu->addAction(QStringLiteral("引擎设置…"));
    engineSettings->setObjectName(QStringLiteral("compileEngineSettingsAction"));
    connect(engineSettings, &QAction::triggered, this, &MainWindow::onEngineSettings);

    QMenu* syncMenu = menuBar()->addMenu(QStringLiteral("同步"));
    QAction* syncNow = syncMenu->addAction(QStringLiteral("立即同步"));
    syncNow->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Y")));
    connect(syncNow, &QAction::triggered, this, &MainWindow::onSyncNow);
    syncMenu->addSeparator();
    QAction* collabPanel = syncMenu->addAction(QStringLiteral("协作面板…"));
    collabPanel->setObjectName(QStringLiteral("openCollaborationPanel"));
    connect(collabPanel, &QAction::triggered, this, &MainWindow::onCollaborationPanel);

    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("帮助"));
    QAction* welcomeAction = helpMenu->addAction(QStringLiteral("欢迎页"));
    welcomeAction->setObjectName(QStringLiteral("helpWelcomeAction"));
    welcomeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F1")));
    welcomeAction->setToolTip(QStringLiteral("新建 / 打开 / 模板 / 示例四选一（Ctrl+Shift+F1）"));
    connect(welcomeAction, &QAction::triggered, this, &MainWindow::showWelcomePage);
    helpMenu->addSeparator();
    m_actCheckUpdate = helpMenu->addAction(QStringLiteral("检查更新…"));
    connect(m_actCheckUpdate, &QAction::triggered, this, &MainWindow::onCheckUpdate);

    helpMenu->addSeparator();
    QAction* actAbout = helpMenu->addAction(QStringLiteral("关于 Thesium…"));
    connect(actAbout, &QAction::triggered, this, []() {
        const QString ver = QCoreApplication::applicationVersion();
        QMessageBox::about(nullptr, QStringLiteral("关于 Thesium"),
            QStringLiteral("<div align='center'>"
              "<img src=':/icons/paperstudio-64.png' width='64' height='64'><br>"
              "<h2 style='margin:8px 0 4px;'>Thesium</h2>"
              "<p style='color:#64748b;margin:0;'>论文专用原生桌面编辑器</p>"
              "<p style='color:#64748b;margin:4px 0 0;'>版本 %1</p>"
              "<p style='margin:12px 0 0;'>像 Word 一样写，像 LaTeX 一样排，文献不用离开编辑器。</p>"
              "</div>").arg(ver));
    });

    QMenu* viewMenu = menuBar()->addMenu(QStringLiteral("视图"));
    // 第二批：视图菜单此前把模式、面板、布局、节点编辑混在一起，按用途分组。
    QMenu* modeMenu = viewMenu->addMenu(QStringLiteral("模式"));
    modeMenu->addAction(m_actSource);
    modeMenu->addAction(m_actVisual);
    modeMenu->addAction(m_actToggleCompare);

    QMenu* panelMenu = viewMenu->addMenu(QStringLiteral("面板"));
    panelMenu->setObjectName(QStringLiteral("viewPanelMenu"));
    panelMenu->addAction(m_actBibliography);
    panelMenu->addAction(m_actPdf);
    panelMenu->addAction(m_actTriPane);
    panelMenu->addAction(m_actTaskWorkbench);

    viewMenu->addSeparator();
    // 6.1.2：默认布局可能被拖坏且没有回到可用状态的入口，这里补一键恢复。
    m_actResetLayout = viewMenu->addAction(QStringLiteral("重置布局"));
    m_actResetLayout->setObjectName(QStringLiteral("viewResetLayoutAction"));
    m_actResetLayout->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+0")));
    m_actResetLayout->setToolTip(QStringLiteral("把分栏与侧栏恢复到默认比例（Ctrl+Shift+0）"));
    connect(m_actResetLayout, &QAction::triggered, this, &MainWindow::onResetLayout);
    QAction* focusWriting = viewMenu->addAction(QStringLiteral("专注写作"));
    focusWriting->setObjectName(QStringLiteral("viewFocusWritingAction"));
    focusWriting->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F11")));
    focusWriting->setToolTip(QStringLiteral("隐藏侧栏与日志，编辑器占满窗口（Ctrl+Shift+F11）"));
    connect(focusWriting, &QAction::triggered, this, &MainWindow::onFocusWriting);

    viewMenu->addSeparator();
    QAction* editNode = viewMenu->addAction(QStringLiteral("编辑当前节点…"));
    editNode->setShortcut(QKeySequence(QStringLiteral("F2")));
    connect(editNode, &QAction::triggered, this, &MainWindow::onEditCurrentNode);
    QAction* insertNode = viewMenu->addAction(QStringLiteral("在当前节点后插入…"));
    connect(insertNode, &QAction::triggered, this, &MainWindow::onInsertCurrentNode);

    QToolBar* toolbar = addToolBar(QStringLiteral("主工具栏"));
    toolbar->setObjectName(QStringLiteral("mainToolbar"));
    toolbar->addAction(m_actSource);
    toolbar->addAction(m_actVisual);
    toolbar->addSeparator();
    toolbar->addAction(m_actCompile);
    toolbar->addSeparator();
    toolbar->addAction(m_actBibliography);
    toolbar->addAction(m_actPdf);
    toolbar->addAction(m_actTriPane);
    toolbar->addAction(m_actTaskWorkbench);
    toolbar->addSeparator();
    if (m_actResetLayout) toolbar->addAction(m_actResetLayout);
    toolbar->addSeparator();
    m_syncLabel = new QLabel(QStringLiteral("同步：未配置"), this);
    m_syncLabel->setObjectName(QStringLiteral("syncLabel"));
    toolbar->addWidget(m_syncLabel);
    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    toolbar->addWidget(m_statusLabel);

    // 语义化工具栏按钮：QSS 用主按钮样式突出「编译 PDF」
    if (auto* b = qobject_cast<QToolButton*>(toolbar->widgetForAction(m_actCompile))) {
        b->setObjectName(QStringLiteral("compileButton"));
    }
    if (auto* b = qobject_cast<QToolButton*>(toolbar->widgetForAction(m_actSource))) {
        b->setObjectName(QStringLiteral("modeSource"));
    }
    if (auto* b = qobject_cast<QToolButton*>(toolbar->widgetForAction(m_actVisual))) {
        b->setObjectName(QStringLiteral("modeVisual"));
    }

    // ---- WPS 风格多页签 Ribbon：v5.3 起由 Word Shell 直接托管，不再挂主窗口工具栏 ----
    m_ribbonBar = new paper::RibbonBar(nullptr);

    auto addFmt = [this](int tab, const QString& group, const QString& text,
                         const QString& name, paper::VisualEditor::FormatKind kind) {
        QAction* a = m_ribbonBar->addAction(tab, group, text, name, true);
        connect(a, &QAction::triggered, this,
                [this, kind]() { m_visualEditor->applyFormat(kind); });
        return a;
    };

    // 开始：字体 / 段落 / 编辑
    addFmt(0, QStringLiteral("字体"), QStringLiteral("B"),
           QStringLiteral("formatBold"), paper::VisualEditor::FormatKind::Bold);
    addFmt(0, QStringLiteral("字体"), QStringLiteral("I"),
           QStringLiteral("formatItalic"), paper::VisualEditor::FormatKind::Italic);
    addFmt(0, QStringLiteral("字体"), QStringLiteral("U"),
           QStringLiteral("formatUnderline"), paper::VisualEditor::FormatKind::Underline);
    QComboBox* style = m_ribbonBar->addComboBox(
        0, QStringLiteral("字体"), QStringLiteral("formatStyleCombo"),
        {QStringLiteral("正文"), QStringLiteral("标题 1"), QStringLiteral("标题 2"),
         QStringLiteral("标题 3"), QStringLiteral("标题 4"), QStringLiteral("标题 5"),
         QStringLiteral("标题 6")});
    connect(style, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!m_visualEditor || idx < 0 || idx > 6) return;
        static const paper::VisualEditor::FormatKind kinds[7] = {
            paper::VisualEditor::FormatKind::Normal, paper::VisualEditor::FormatKind::H1,
            paper::VisualEditor::FormatKind::H2, paper::VisualEditor::FormatKind::H3,
            paper::VisualEditor::FormatKind::H4, paper::VisualEditor::FormatKind::H5,
            paper::VisualEditor::FormatKind::H6};
        m_visualEditor->applyFormat(kinds[idx]);
    });
    QComboBox* size = m_ribbonBar->addComboBox(
        0, QStringLiteral("字体"), QStringLiteral("formatFontSizeCombo"),
        {QStringLiteral("9"), QStringLiteral("10"), QStringLiteral("11"), QStringLiteral("12"),
         QStringLiteral("14"), QStringLiteral("16"), QStringLiteral("18"), QStringLiteral("24")});
    size->setCurrentIndex(2);
    connect(size, &QComboBox::currentIndexChanged, this, [this, size](int) {
        if (m_visualEditor) {
            m_visualEditor->applyFormat(paper::VisualEditor::FormatKind::Size,
                                        size->currentText().toInt());
        }
    });
    QAction* color = m_ribbonBar->addAction(0, QStringLiteral("字体"), QStringLiteral("颜色"),
                                            QStringLiteral("formatColorButton"));
    connect(color, &QAction::triggered, this, &MainWindow::onFormatColor);

    addFmt(0, QStringLiteral("段落"), QStringLiteral("左对齐"),
           QStringLiteral("formatAlignLeft"), paper::VisualEditor::FormatKind::AlignLeft);
    addFmt(0, QStringLiteral("段落"), QStringLiteral("居中"),
           QStringLiteral("formatAlignCenter"), paper::VisualEditor::FormatKind::AlignCenter);
    addFmt(0, QStringLiteral("段落"), QStringLiteral("右对齐"),
           QStringLiteral("formatAlignRight"), paper::VisualEditor::FormatKind::AlignRight);
    addFmt(0, QStringLiteral("段落"), QStringLiteral("两端对齐"),
           QStringLiteral("formatAlignJustify"), paper::VisualEditor::FormatKind::AlignJustify);
    auto* lineSpacing = m_ribbonBar->addAction(0, QStringLiteral("段落"), QStringLiteral("1.5 倍行距"),
                                               QStringLiteral("formatLineSpacing15"));
    connect(lineSpacing, &QAction::triggered, this, [this]() {
        m_visualEditor->applyFormat(paper::VisualEditor::FormatKind::LineSpacing, 1.5);
    });
    auto* doubleSpacing = m_ribbonBar->addAction(0, QStringLiteral("段落"), QStringLiteral("2 倍行距"),
                                                 QStringLiteral("formatLineSpacing20"));
    connect(doubleSpacing, &QAction::triggered, this, [this]() {
        m_visualEditor->applyFormat(paper::VisualEditor::FormatKind::LineSpacing, 2.0);
    });
    auto* paraSpacing = m_ribbonBar->addAction(0, QStringLiteral("段落"), QStringLiteral("段间距…"),
                                               QStringLiteral("formatParagraphSpacing"));
    connect(paraSpacing, &QAction::triggered, this, [this]() {
        bool ok = false;
        const double pt = QInputDialog::getDouble(this, QStringLiteral("段间距"),
                                                  QStringLiteral("段后间距（pt）"), 6.0, 0.0, 72.0,
                                                  1, &ok);
        if (ok) m_visualEditor->applyFormat(paper::VisualEditor::FormatKind::ParagraphSpacing, pt);
    });
    addFmt(0, QStringLiteral("段落"), QStringLiteral("项目列表"),
           QStringLiteral("formatListBullet"), paper::VisualEditor::FormatKind::Bullet);
    addFmt(0, QStringLiteral("段落"), QStringLiteral("编号列表"),
           QStringLiteral("formatListNumber"), paper::VisualEditor::FormatKind::Number);

    QAction* fmtUndo = m_ribbonBar->addAction(0, QStringLiteral("编辑"), QStringLiteral("撤销"),
                                              QStringLiteral("formatUndo"));
    connect(fmtUndo, &QAction::triggered, this, &MainWindow::onUndo);
    QAction* fmtRedo = m_ribbonBar->addAction(0, QStringLiteral("编辑"), QStringLiteral("重做"),
                                              QStringLiteral("formatRedo"));
    connect(fmtRedo, &QAction::triggered, this, &MainWindow::onRedo);
    QAction* findReplaceAction = m_ribbonBar->addAction(0, QStringLiteral("编辑"),
                                                        QStringLiteral("查找替换"),
                                                        QStringLiteral("formatFindReplace"));
    connect(findReplaceAction, &QAction::triggered, this, [this]() {
        if (!m_wordShell || !m_wordShell->findReplaceBar()) return;
        m_wordShell->findReplaceBar()->setVisible(!m_wordShell->findReplaceBar()->isVisible());
    });

    // 插入：表格 / 图片 / 节点
    QAction* table = m_ribbonBar->addAction(1, QStringLiteral("内容"), QStringLiteral("表格"),
                                            QStringLiteral("insertTable"));
    connect(table, &QAction::triggered, this, &MainWindow::onInsertTable);
    QAction* image = m_ribbonBar->addAction(1, QStringLiteral("内容"), QStringLiteral("图片"),
                                            QStringLiteral("insertImage"));
    connect(image, &QAction::triggered, this, &MainWindow::onInsertImage);
    QAction* ribbonInsertNode = m_ribbonBar->addAction(1, QStringLiteral("节点"), QStringLiteral("插入节点…"),
                                                       QStringLiteral("insertNode"));
    connect(ribbonInsertNode, &QAction::triggered, this, &MainWindow::onInsertCurrentNode);
    QAction* exportWord = m_ribbonBar->addAction(1, QStringLiteral("Word"), QStringLiteral("导出 .docx"),
                                                 QStringLiteral("fileExportDocx"));
    connect(exportWord, &QAction::triggered, this, &MainWindow::onExportDocx);
    QAction* importWord = m_ribbonBar->addAction(1, QStringLiteral("Word"), QStringLiteral("导入 .docx"),
                                                 QStringLiteral("fileImportDocx"));
    connect(importWord, &QAction::triggered, this, &MainWindow::onImportDocx);
    QAction* imageSize = m_ribbonBar->addAction(1, QStringLiteral("图片"), QStringLiteral("图片尺寸…"),
                                                QStringLiteral("insertImageSize"));
    connect(imageSize, &QAction::triggered, this, &MainWindow::onEditImageSize);

    // 页面：纸张观感 / 页边距 / PDF 适配
    m_actRuler = m_ribbonBar->addAction(2, QStringLiteral("纸张"), QStringLiteral("标尺"),
                                        QStringLiteral("pageRuler"), true);
    connect(m_actRuler, &QAction::triggered, this,
            [this](bool on) {
                if (m_wordShell && m_wordShell->paperPage()) {
                    m_wordShell->paperPage()->setRulerVisible(on);
                }
            });
    m_actPageMargins = m_ribbonBar->addAction(2, QStringLiteral("纸张"), QStringLiteral("页边距"),
                                              QStringLiteral("pageMargins"));
    connect(m_actPageMargins, &QAction::triggered, this, &MainWindow::onChangePageMargins);
    QAction* fitPage = m_ribbonBar->addAction(2, QStringLiteral("PDF 视图"), QStringLiteral("整页"),
                                              QStringLiteral("pdfFitPage"));
    connect(fitPage, &QAction::triggered, this, [this]() { m_pdfPreview->fitPage(); });
    QAction* fitWidth = m_ribbonBar->addAction(2, QStringLiteral("PDF 视图"), QStringLiteral("适宽"),
                                               QStringLiteral("pdfFitWidth"));
    connect(fitWidth, &QAction::triggered, this, [this]() { m_pdfPreview->fitWidth(); });

    // 引用：文献 / 断链检查 / 节点编辑
    QAction* bib = m_ribbonBar->addAction(3, QStringLiteral("文献"), QStringLiteral("文献"),
                                          QStringLiteral("refBibliography"));
    connect(bib, &QAction::triggered, this, [this]() {
        m_actBibliography->trigger();
        m_sideTabs->setCurrentIndex(0);
        m_sideDock->show();
    });
    QAction* health = m_ribbonBar->addAction(3, QStringLiteral("文献"), QStringLiteral("检查断链"),
                                             QStringLiteral("refCheckLinks"));
    connect(health, &QAction::triggered, this, &MainWindow::onCheckLinksExplicit);
    QAction* crossRef = m_ribbonBar->addAction(3, QStringLiteral("引用"), QStringLiteral("交叉引用…"),
                                               QStringLiteral("refInsertCrossRef"));
    connect(crossRef, &QAction::triggered, this, &MainWindow::onInsertCrossRef);
    QAction* ribbonEditNode = m_ribbonBar->addAction(3, QStringLiteral("节点"), QStringLiteral("编辑节点…"),
                                                     QStringLiteral("refEditNode"));
    connect(ribbonEditNode, &QAction::triggered, this, &MainWindow::onEditCurrentNode);

    // 审阅：PDF 预览 / 更新检查
    QAction* pdf = m_ribbonBar->addAction(4, QStringLiteral("校对"), QStringLiteral("PDF 预览"),
                                          QStringLiteral("reviewPdf"));
    connect(pdf, &QAction::triggered, this, [this]() {
        m_actPdf->trigger();
        m_sideTabs->setCurrentIndex(1);
        m_sideDock->show();
    });
    QAction* update = m_ribbonBar->addAction(4, QStringLiteral("校对"), QStringLiteral("检查更新"),
                                             QStringLiteral("reviewUpdate"));
    connect(update, &QAction::triggered, this, &MainWindow::onCheckUpdate);
    QAction* compare = m_ribbonBar->addAction(4, QStringLiteral("校对"), QStringLiteral("文档比较…"),
                                              QStringLiteral("reviewCompare"));
    connect(compare, &QAction::triggered, this, &MainWindow::onCompareDocument);
    QAction* track = m_ribbonBar->addAction(4, QStringLiteral("校对"), QStringLiteral("修订标记…"),
                                            QStringLiteral("reviewTrackChanges"));
    connect(track, &QAction::triggered, this, &MainWindow::onTrackChanges);
    QAction* fidelity = m_ribbonBar->addAction(4, QStringLiteral("校对"), QStringLiteral("保真复核…"),
                                               QStringLiteral("reviewFidelity"));
    connect(fidelity, &QAction::triggered, this, &MainWindow::onFidelityCheck);

    // 视图：模式 / 对照窗格
    QAction* sourceMode = m_ribbonBar->addAction(5, QStringLiteral("视图"), QStringLiteral("代码模式"),
                                                 QStringLiteral("viewSource"), true);
    sourceMode->setChecked(true);
    connect(sourceMode, &QAction::triggered, this, [this]() { setViewMode(0); });
    QAction* visualMode = m_ribbonBar->addAction(5, QStringLiteral("视图"), QStringLiteral("排版模式"),
                                                 QStringLiteral("viewVisual"), true);
    connect(visualMode, &QAction::triggered, this, [this]() { setViewMode(1); });
    QAction* showInSource = m_ribbonBar->addAction(5, QStringLiteral("视图"),
                                                   QStringLiteral("在源码中显示"),
                                                   QStringLiteral("viewShowInSource"));
    connect(showInSource, &QAction::triggered, this, &MainWindow::onShowInSource);
    m_ribbonBar->setSourceMode(false);
}

void MainWindow::createLayout() {
    m_sourceEditor = new paper::SourceEditor(this);
    m_visualEditor = new paper::VisualEditor(this);

    // Office 格式快捷键由 VisualEditor 自己处理：QTextEdit 会抢占 Ctrl+E 等
    // ShortcutOverride，父窗口 QShortcut 在真实输入时并不可靠。
    connect(m_visualEditor, &QTextEdit::selectionChanged,
            this, &MainWindow::updateFormatToolbarState);
    connect(m_visualEditor, &QTextEdit::cursorPositionChanged,
            this, &MainWindow::updateFormatToolbarState);

    // v5.3 双 Shell：两套完全独立的界面，编辑器由各自外壳托管
    m_modeHost = new paper::ModeHost(this);
    m_latexShell = new paper::LatexModeShell(m_sourceEditor, nullptr);
    m_wordShell = new paper::WordModeShell(m_visualEditor, m_ribbonBar, nullptr);
    m_paperPage = m_wordShell->paperPage();
    m_visualEditor->setParagraphLayout(m_config.visualFirstLineIndentChars,
                                       m_config.visualLineHeight,
                                       m_config.visualParagraphBottomPx);
    m_visualEditor->setSpellCheckEnabled(m_config.enableSpellCheck);
    if (m_paperPage) {
        m_paperPage->setContentMargin(qRound(m_config.pageMarginCm * 38));
        m_paperPage->setRulerVisible(m_actRuler && m_actRuler->isChecked());
    }

    m_primarySourceEditor = m_sourceEditor;
    m_primaryVisualEditor = m_visualEditor;
    m_primaryLatexShell = m_latexShell;
    m_primaryWordShell = m_wordShell;

    m_modeHost->registerShell(0, m_latexShell);
    m_modeHost->registerShell(1, m_wordShell);
    connect(m_modeHost, &paper::ModeHost::modeChanged, this,
            [this](int mode, int) {
                m_lastMode = mode;
                applyPdfPanePlacement();
            });

    // Shell 专属交互：大纲跳转、日志定位、查找
    connect(m_latexShell->outline(), &paper::ChapterOutline::nodeActivated,
            this, &MainWindow::onOutlineActivated);
    connect(m_wordShell->outline(), &paper::ChapterOutline::nodeActivated,
            this, &MainWindow::onOutlineActivated);
    connect(m_latexShell->outline(), &paper::ChapterOutline::lineActivated,
            this, &MainWindow::onCompileErrorActivated);
    connect(m_wordShell->outline(), &paper::ChapterOutline::lineActivated,
            this, &MainWindow::onCompileErrorActivated);
    connect(m_wordShell->findReplaceBar(), &paper::FindReplaceBar::findRequested,
            this, &MainWindow::onVisualFindRequested);
    connect(m_wordShell->findReplaceBar(), &paper::FindReplaceBar::replaceRequested,
            this, &MainWindow::onVisualReplaceRequested);
    connect(m_wordShell->findReplaceBar(), &paper::FindReplaceBar::replaceAllRequested,
            this, &MainWindow::onVisualReplaceAllRequested);
    connect(m_wordShell->findReplaceBar(), &paper::FindReplaceBar::closeRequested,
            m_wordShell->findReplaceBar(), &QWidget::hide);
    connect(m_latexShell->logPanel(), &paper::CompileLogPanel::errorActivated,
            this, &MainWindow::onCompileErrorActivated);
    connect(m_latexShell->findBar(), &QLineEdit::textChanged,
            this, &MainWindow::onFindTextChanged);

    m_layoutSaveTimer = new QTimer(this);
    m_layoutSaveTimer->setSingleShot(true);
    m_layoutSaveTimer->setInterval(300);

    // 文献 + PDF 合并为右侧单一 dock + 标签页，PDF 独占区域获得更好的长宽比
    m_bibPanel = new paper::BibliographyPanel(&m_library,
                                              paper::AppConfig::defaultCachePath(), this);
    m_pdfPreview = new paper::PdfPreview(this);

    m_sideTabs = new QTabWidget(this);
    m_sideTabs->setObjectName(QStringLiteral("sidePanelTabs"));
    m_sideTabs->addTab(m_bibPanel, QStringLiteral("文献"));
    m_sideTabs->addTab(m_pdfPreview, QStringLiteral("PDF 预览"));
    m_symbolPanelHost = new QWidget(this);
    m_symbolPanelHost->setObjectName(QStringLiteral("symbolPanelHost"));
    auto* symbolHostLayout = new QVBoxLayout(m_symbolPanelHost);
    auto* symbolPanel = new paper::SymbolPanel(m_symbolPanelHost);
    symbolHostLayout->addWidget(symbolPanel);
    connect(symbolPanel, &paper::SymbolPanel::symbolSelected, this, [this](const QString& latex) {
        if (m_primarySourceEditor) {
            m_primarySourceEditor->insertPlainText(latex);
            m_primarySourceEditor->setFocus();
        }
    });
    m_sideTabs->addTab(m_symbolPanelHost, QStringLiteral("符号"));
    m_sideTabs->setCurrentIndex(0);
    connect(m_bibPanel, &paper::BibliographyPanel::styleManagerRequested,
            this, &MainWindow::onStyleManager);
    connect(m_bibPanel, &paper::BibliographyPanel::fullTextRequested,
            this, &MainWindow::onFullTextRequested);

    m_sideDock = new QDockWidget(QStringLiteral("文献 / PDF 预览"), this);
    m_sideDock->setObjectName(QStringLiteral("sideDock"));
    m_sideDock->setWidget(m_sideTabs);
    addDockWidget(Qt::RightDockWidgetArea, m_sideDock);
    resizeDocks({m_sideDock}, {460}, Qt::Horizontal);

    // v5.6：源码 ↔ PDF 语义级同步（SyncTeX 正向/反向定位）
    m_sourcePdfSync = new paper::SourcePdfSyncController(
        m_sourceEditor, m_pdfPreview, &m_synctex, this);

    // 两个菜单/工具栏按钮保留勾选态、互斥单选：勾选者即当前标签
    connect(m_actBibliography, &QAction::triggered, this, [this](bool on) {
        if (on) {
            m_sideDock->show();
            m_sideDock->raise();
            m_sideTabs->setCurrentIndex(0);
        } else {
            m_sideDock->hide();
        }
    });
    connect(m_actPdf, &QAction::triggered, this, [this](bool on) {
        if (on) {
            m_sideDock->show();
            m_sideDock->raise();
            m_sideTabs->setCurrentIndex(1);
        } else {
            m_sideDock->hide();
        }
    });
    connect(m_sideTabs, &QTabWidget::currentChanged, this,
            [this](int) { syncSidePanelActions(); });
    connect(m_sideDock, &QDockWidget::visibilityChanged, this,
            [this](bool) { syncSidePanelActions(); });

    connect(m_sourceEditor, &paper::SourceEditor::sourceChanged,
            this, &MainWindow::onSourceTextChanged);
    connect(m_visualEditor, &paper::VisualEditor::viewActivated,
            this, &MainWindow::onViewActivated);
}

void MainWindow::syncSidePanelActions() {
    const QSignalBlocker b1(m_actBibliography), b2(m_actPdf);
    const bool visible = m_sideDock && m_sideDock->isVisible();
    const int idx = m_sideTabs ? m_sideTabs->currentIndex() : 0;
    m_actBibliography->setChecked(visible && idx == 0);
    m_actPdf->setChecked(visible && idx == 1);
}

void MainWindow::setStatus(const QString& text) {
    m_lastStatusText = text;
    if (m_statusLabel) m_statusLabel->setText(text);
    syncStatusPrefix(text);
}

void MainWindow::syncStatusPrefix(const QString& text) {
    if (m_latexShell && m_lastMode == 0) m_latexShell->setStatusText(text);
    if (m_wordShell && m_lastMode == 1) m_wordShell->setStatusText(text);
}

void MainWindow::refreshOutlines() {
    if (!m_latexShell || !m_wordShell) return;
    paper::DocumentModel* model = activeModel();
    const paper::StructureTree tree =
        paper::StructureConverter::fromAst(model->ast(), model->source());
    m_latexShell->outline()->setFullStructure(tree, m_lastMissingMap, m_compileErrorLines);
    m_wordShell->outline()->setFullStructure(tree, m_lastMissingMap, m_compileErrorLines);
}

void MainWindow::refreshAllPanels() {
    // 引用显示随当前文献格式同步：数字制显示 [1]，著者-出版年制显示 (作者, 年份)。
    QSettings citationSettings;
    const QString styleId = citationSettings.value(
        QStringLiteral("citation/styleId"), QStringLiteral("gbt7714")).toString();
    m_visualEditor->setCitationLabels(PaperStudio::Bib::CitationService::citationLabels(
        activeModel()->source(), m_library, styleId));
    refreshOutlines();
    updateFormatToolbarState();
    if (m_wordShell) {
        const paper::TextStats stats =
            paper::TextStatistics::count(activeModel()->source());
        m_wordShell->setWordCount(stats.words, stats.estimatedPages);
    }
}

void MainWindow::onOutlineActivated(const QString& nodeId, int sourceOffset) {
    Q_UNUSED(nodeId);
    const int pos = qBound(0, sourceOffset, activeModel()->source().size());
    if (m_lastMode == 0) {
        QTextCursor c = m_sourceEditor->textCursor();
        c.setPosition(pos);
        m_sourceEditor->setTextCursor(c);
        m_sourceEditor->setFocus();
        activeController()->onSourceEdited(pos);
    } else {
        if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();
        const int projPos = activeController()->switchToVisual(pos);
        m_visualEditor->renderProjection(projPos);
        m_visualEditor->setFocus();
        m_visualEditor->highlightNode(nodeId);
    }
}

void MainWindow::onCompileErrorActivated(int userLine) {
    setViewMode(0);
    QTextDocument* doc = m_sourceEditor->document();
    const int pos = doc->findBlockByNumber(qMax(0, userLine - 1)).position();
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(pos);
    m_sourceEditor->setTextCursor(c);
    m_sourceEditor->setFocus();
}

void MainWindow::onFindTextChanged(const QString& text) {
    if (!m_sourceEditor) return;
    if (text.isEmpty()) return;
    QTextDocument::FindFlags flags;
    QTextCursor c = m_sourceEditor->document()->find(text, m_sourceEditor->textCursor(), flags);
    if (!c.isNull()) m_sourceEditor->setTextCursor(c);
}

void MainWindow::onShowInSource() {
    setViewMode(0);
    const int viewPos = m_visualEditor->viewCursorToSource();
    const int srcPos = activeController()->switchToSource(viewPos);
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(qMin(srcPos, activeModel()->source().size()));
    m_sourceEditor->setTextCursor(c);
}

QString MainWindow::resolvePandocPath() const {
    if (!m_config.pandocPath.isEmpty() && QFile::exists(m_config.pandocPath)) {
        return m_config.pandocPath;
    }
    const QString bundled = QCoreApplication::applicationDirPath()
        + QStringLiteral("/tools/pandoc/windows/pandoc.exe");
    if (QFile::exists(bundled)) return bundled;
    return QStringLiteral("pandoc"); // 交给 PATH
}

void MainWindow::onExportDocx() {
    const QString out = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出为 Word 文档"), QString(),
        QStringLiteral("Word 文档 (*.docx)"));
    if (out.isEmpty()) return;
    const int answer = QMessageBox::information(
        this, QStringLiteral("导出说明"),
        QStringLiteral("导出由 Pandoc 独立进程完成，Word 视图请以 Microsoft Word 复核为准；\n"
                       "LaTeX 源码不会被修改。是否继续？"),
        QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
    if (answer != QMessageBox::Ok) return;

    QString texPath = m_currentFile;
    if (texPath.isEmpty() || !QFile::exists(texPath)) {
        const QString workDir = buildWorkDir();
        QDir().mkpath(workDir);
        texPath = workDir + QStringLiteral("/export.tex");
        QFile f(texPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::warning(this, QStringLiteral("导出失败"), f.errorString());
            return;
        }
        f.write(activeModel()->source().toUtf8());
        f.close();
    }

    paper::convert::DocxConvertOptions options;
    options.pandocPath = resolvePandocPath();
    options.workDir = QFileInfo(texPath).absolutePath();
    paper::convert::DocxImportPipeline pipeline(options);
    const paper::convert::DocxImportPipeline::ExportResult result =
        pipeline.exportFile(texPath, out);
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), result.error);
        return;
    }

    QMessageBox report(this);
    report.setWindowTitle(QStringLiteral("导出完成"));
    report.setText(QStringLiteral("已导出：") + QFileInfo(out).fileName()
                   + QStringLiteral("\n建议在 Microsoft Word 中做最终版式复核。"));
    report.setDetailedText(result.report.toPlainText());
    report.exec();
    setStatus(QStringLiteral("已导出：") + QFileInfo(out).fileName());
}

void MainWindow::onImportDocx() {
    const QString in = QFileDialog::getOpenFileName(
        this, QStringLiteral("从 Word 文档导入"), QString(),
        QStringLiteral("Word 文档 (*.docx)"));
    if (in.isEmpty()) return;
    const int answer = QMessageBox::information(
        this, QStringLiteral("导入说明"),
        QStringLiteral("Word 文档将转换为新的 LaTeX 任务文档并单独打开；\n"
                       "当前文档不会被覆盖，复杂格式会生成损耗报告。是否继续？"),
        QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
    if (answer != QMessageBox::Ok) return;

    paper::convert::DocxConvertOptions options;
    options.pandocPath = resolvePandocPath();
    options.workDir = QDir(buildWorkDir()).absoluteFilePath(
        QStringLiteral("import-%1").arg(QDateTime::currentMSecsSinceEpoch()));
    options.mediaDir = QDir(options.workDir).absoluteFilePath(QStringLiteral("media"));
    paper::convert::DocxImportPipeline pipeline(options);
    const paper::convert::DocxImportPipeline::ImportResult result =
        pipeline.importFile(in);
    if (!result.ok) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), result.error);
        return;
    }

    // 作为新文档登记到任务工作区；不覆盖当前文档的真相。
    ensureTaskWorkbench();
    onTaskOpenDocuments({ result.texPath });

    QMessageBox report(this);
    report.setWindowTitle(QStringLiteral("导入完成"));
    report.setText(QStringLiteral("已作为新任务文档打开：")
                   + QFileInfo(result.texPath).fileName());
    report.setDetailedText(result.report.toPlainText());
    report.exec();
    setStatus(QStringLiteral("已从 Word 导入：") + QFileInfo(in).fileName());
}

void MainWindow::onTemplateStyle() {
    paper::convert::TemplateLibrary templates;
    paper::convert::StyleManager styles;
    paper::TemplateStyleDialog dialog(&templates, &styles,
                                      activeModel()->source(), this);
    if (dialog.exec() != QDialog::Accepted || !dialog.changed()) return;
    const QString updated = dialog.resultSource();
    if (updated == activeModel()->source()) return;
    activeModel()->replaceAll(updated, QStringLiteral("template-style"));
    mirrorActiveToGlobal();
    if (m_sourceEditor) m_sourceEditor->setSourceSilently(updated);
    if (m_visualEditor) m_visualEditor->renderProjection();
    markDirty();
    onHealthCheck();
    refreshAllPanels();
    setStatus(QStringLiteral("已套用模板/样式（可撤销）"));
}

void MainWindow::onCollaborationPanel() {
    paper::sync::CollaborationConfig config;
    config.serverUrl = m_config.collaborationUrl;
    config.token = m_config.collaborationToken;
    config.userId = m_config.collaborationUserId;
    config.displayName = m_config.collaborationDisplayName;
    config.color = m_config.collaborationColor;
    config.ignoreSslErrors = m_config.collaborationIgnoreSslErrors;

    QString docId = collaborationDocId();
    if (docId.isEmpty()) docId = QStringLiteral("default");

    paper::CollaborationPanelDialog dialog(config, docId, this);
    connect(&dialog, &paper::CollaborationPanelDialog::openSettingsRequested,
            this, &MainWindow::onSettings);
    dialog.exec();
}

void MainWindow::onExportSubmission() {
    if (m_currentFile.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("导出投稿包"),
                                 QStringLiteral("请先打开一个 .tex 项目文件。"));
        return;
    }
    const QFileInfo mainFile(m_currentFile);
    const QString projectRoot = mainFile.absolutePath();
    const QString suggested = QDir(projectRoot)
                                  .filePath(mainFile.completeBaseName() +
                                            QStringLiteral("-submission.zip"));
    QString outZip = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出投稿包"), suggested,
        QStringLiteral("ZIP 包 (*.zip)"));
    if (outZip.isEmpty()) return;
    if (!outZip.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) outZip += QStringLiteral(".zip");

    QMessageBox optionsBox(this);
    optionsBox.setWindowTitle(QStringLiteral("投稿包选项"));
    optionsBox.setText(QStringLiteral("将当前项目打包为投稿 ZIP，并附预检报告、编译日志与投稿信模板。"));
    QCheckBox anonymize(QStringLiteral("双盲匿名（替换主文件作者/单位/邮箱/ORCID）"), &optionsBox);
    anonymize.setObjectName(QStringLiteral("submissionAnonymize"));
    optionsBox.setCheckBox(&anonymize);
    optionsBox.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
    if (optionsBox.exec() != QMessageBox::Ok) return;

    paper::SubmissionOptions options;
    options.anonymize = anonymize.isChecked();

    QStringList knownKeys;
    for (const auto& entry : m_library.all()) knownKeys.append(entry.key);

    setStatus(QStringLiteral("正在生成投稿包…"));
    const paper::SubmissionResult result = paper::SubmissionPackager::build(
        m_currentFile, projectRoot, outZip, activeModel()->source(), options,
        knownKeys, m_lastCompilePdf, m_lastCompileLog);
    if (!result.ok) {
        QMessageBox::critical(this, QStringLiteral("投稿包导出失败"), result.error);
        setStatus(QStringLiteral("投稿包导出失败：%1").arg(result.error));
        return;
    }

    QStringList lines;
    const int maxLines = 8;
    for (int i = 0; i < result.issues.size() && i < maxLines; ++i) {
        const paper::SubmissionIssue& issue = result.issues.at(i);
        lines << QStringLiteral("[%1] %2").arg(issue.severity, issue.message);
    }
    if (result.issues.size() > maxLines) {
        lines << QStringLiteral("…另有 %1 条见包内 submission-report.json")
                     .arg(result.issues.size() - maxLines);
    }
    const QString detail = lines.isEmpty()
                               ? QStringLiteral("未发现资源或引用问题。")
                               : lines.join(QLatin1Char('\n'));
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("投稿包已生成"));
    box.setIcon(result.hasBlockingIssues() ? QMessageBox::Warning : QMessageBox::Information);
    box.setText(QStringLiteral("已生成 %1 个文件的投稿包。").arg(result.fileCount));
    box.setInformativeText(detail);
    box.setDetailedText(QStringLiteral("路径：%1\n大小：%2 字节\n问题：%3 条")
                            .arg(result.packagePath)
                            .arg(result.bytes)
                            .arg(result.issues.size()));
    box.exec();
    setStatus(QStringLiteral("投稿包已生成：%1 · %2 个文件")
                  .arg(QFileInfo(result.packagePath).fileName())
                  .arg(result.fileCount));
}

void MainWindow::onFidelityCheck() {
    const QString docx = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择要复核的 .docx"), QString(),
        QStringLiteral("Word 文档 (*.docx)"));
    if (docx.isEmpty()) return;

    const paper::RenderTools tools = paper::detectRenderTools();
    const paper::RenderTier tier = paper::tierFromEnvironment(tools);
    const QString outDir = QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation) + QStringLiteral("/fidelity");
    QDir().mkpath(outDir);
    m_pendingFidelityPdf = outDir + QStringLiteral("/fidelity-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".pdf");

    if (tier == paper::RenderTier::Exact) {
        if (!m_wordRender) {
            m_wordRender = new paper::WordRenderService(this);
            connect(m_wordRender, &paper::WordRenderService::renderFinished,
                    this, &MainWindow::onFidelityFinished);
        }
        m_wordRender->setExecutablePath(tools.powerShellPath);
        setStatus(QStringLiteral("Exact 档：正在用 Microsoft Word COM 导出复核 PDF…"));
        m_wordRender->renderAsync(docx, m_pendingFidelityPdf);
        return;
    }
    if (tier == paper::RenderTier::Approx) {
        if (!m_libreOfficeRender) {
            m_libreOfficeRender = new paper::LibreOfficeRenderService(this);
            connect(m_libreOfficeRender, &paper::LibreOfficeRenderService::renderFinished,
                    this, &MainWindow::onFidelityFinished);
        }
        m_libreOfficeRender->setExecutablePath(tools.libreOfficePath);
        setStatus(QStringLiteral("Approx 档：正在用 LibreOffice 导出复核 PDF…"));
        m_libreOfficeRender->renderAsync(docx, m_pendingFidelityPdf);
        return;
    }

    setStatus(QStringLiteral("Compat 档：本机未检测到 Word/LibreOffice，无法进行像素级复核"));
    QMessageBox::information(
        this, QStringLiteral("保真分档"),
        QStringLiteral("当前环境为 Compat 档：\n")
        + paper::tierDescription(tier)
        + QStringLiteral("。\n\n像素级 Exact 复核需要 Windows + Microsoft Word COM；")
        + QStringLiteral("Approx 档需要 LibreOffice。编辑器仍可正常编辑与导出。"));
}

void MainWindow::onFidelityFinished(bool ok, const QString& error) {
    if (!ok || !QFile::exists(m_pendingFidelityPdf)) {
        setStatus(QStringLiteral("保真复核失败：") + error);
        QMessageBox::warning(this, QStringLiteral("保真复核失败"), error);
        return;
    }
    if (!m_pdfPreview->loadPdf(m_pendingFidelityPdf)) {
        setStatus(QStringLiteral("复核 PDF 生成但无法载入预览"));
        return;
    }
    if (m_sideDock) {
        m_sideDock->show();
        m_sideDock->raise();
    }
    if (m_sideTabs) m_sideTabs->setCurrentWidget(m_pdfPreview);
    syncSidePanelActions();
    setStatus(QStringLiteral("保真复核完成：") + QFileInfo(m_pendingFidelityPdf).fileName());
}

paper::DocumentSnapshot MainWindow::currentSnapshot() const {
    paper::DocumentSnapshot snap;
    snap.filePath = m_currentFile;
    snap.source = activeModel()->source();
    snap.timestampMs = QDateTime::currentMSecsSinceEpoch();
    const bool sourceMode = activeController()->mode() == paper::EditMode::Source;
    snap.cursorPos = sourceMode ? m_sourceEditor->textCursor().position()
                                : m_visualEditor->viewCursorToSource();
    snap.mode = sourceMode ? QStringLiteral("source") : QStringLiteral("visual");
    snap.dirty = m_dirty;
    return snap;
}

void MainWindow::saveSessionState() {
    paper::SessionState state = m_sessions.loadState();
    state.lastFile = m_currentFile;
    const bool sourceMode = activeController()->mode() == paper::EditMode::Source;
    state.cursorPos = sourceMode ? m_sourceEditor->textCursor().position()
                                 : m_visualEditor->viewCursorToSource();
    state.mode = sourceMode ? QStringLiteral("source") : QStringLiteral("visual");
    m_sessions.saveState(state);
}

void MainWindow::markDirty() {
    m_dirty = true;
    updateTitle();
    publishLocalCrdtChange();
}

void MainWindow::syncDirtyFromSource() {
    // 撤销/重做后若源码已经与磁盘一致，必须清掉标题上的 *；
    // 否则用户会看到“已回到保存点但仍显示未保存”的假脏状态。
    if (m_currentFile.isEmpty()) {
        m_dirty = true;
        updateTitle();
        return;
    }
    QFile file(m_currentFile);
    if (!file.open(QIODevice::ReadOnly)) {
        m_dirty = true;
        updateTitle();
        return;
    }
    const QString onDisk = QString::fromUtf8(file.readAll());
    file.close();
    m_dirty = (onDisk != activeModel()->source());
    updateTitle();
}

void MainWindow::updateTitle() {
    const QString name = m_currentFile.isEmpty()
                             ? QStringLiteral("未命名")
                             : QFileInfo(m_currentFile).fileName();
    setWindowTitle(QStringLiteral("Thesium %1 · %2%3")
                       .arg(QCoreApplication::applicationVersion(), name,
                            m_dirty ? QStringLiteral(" *") : QString()));
}

void MainWindow::updateRecentMenu() {
    if (!m_recentMenu) return;
    m_recentMenu->clear();
    const QStringList recents = m_sessions.loadState().recents;
    for (const QString& path : recents) {
        QAction* action = m_recentMenu->addAction(QFileInfo(path).fileName());
        action->setToolTip(path);
        connect(action, &QAction::triggered, this,
                [this, path]() { openFileQuiet(path); });
    }
    if (recents.isEmpty()) {
        QAction* empty = m_recentMenu->addAction(QStringLiteral("（无）"));
        empty->setEnabled(false);
    }
}

void MainWindow::onAutoSave() {
    if (!m_dirty || activeModel()->source().isEmpty()) return;
    paper::DocumentSnapshot snap = currentSnapshot();
    if (!m_sessions.saveSnapshot(snap)) {
        setStatus(QStringLiteral("自动保存失败"));
        return;
    }
    saveSessionState();
    setStatus(QStringLiteral("已自动保存 %1").arg(QTime::currentTime().toString(
        QStringLiteral("HH:mm:ss"))));
}

void MainWindow::onSaveVersion() {
    if (activeModel()->source().isEmpty()) {
        setStatus(QStringLiteral("空文档无需保存版本"));
        return;
    }
    bool ok = false;
    const QString label = QInputDialog::getText(
        this, QStringLiteral("保存版本"), QStringLiteral("版本说明（可留空）："),
        QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    const paper::VersionRecord rec = m_versions.create(
        m_currentFile, activeModel()->source(), label.trimmed());
    if (rec.id.isEmpty()) {
        setStatus(QStringLiteral("版本保存失败"));
        return;
    }
    setStatus(QStringLiteral("已保存版本：%1")
                  .arg(label.trimmed().isEmpty() ? rec.id : label.trimmed()));
}

void MainWindow::onVersionHistory() {
    paper::VersionHistoryDialog dialog(&m_versions, m_currentFile, activeModel()->source(), this);
    if (dialog.exec() != QDialog::Accepted) return;

    if (dialog.hasMergeResult()) {
        const QString merged = dialog.mergedResult();
        activeModel()->replaceAll(merged, QStringLiteral("merge-version"));
        m_sourceEditor->setSourceSilently(merged);
        m_visualEditor->renderProjection();
        markDirty();
        onHealthCheck();
        setStatus(dialog.mergeConflictCount() == 0
                      ? QStringLiteral("已合并版本（无冲突）")
                      : QStringLiteral("已合并版本，含 %1 处冲突标记")
                            .arg(dialog.mergeConflictCount()));
        return;
    }

    const paper::VersionRecord rec = dialog.restoredVersion();
    if (rec.id.isEmpty()) return;
    activeModel()->replaceAll(rec.source, QStringLiteral("restore-version"));
    m_sourceEditor->setSourceSilently(rec.source);
    m_visualEditor->renderProjection();
    markDirty();
    onHealthCheck();
    setStatus(QStringLiteral("已恢复版本：%1")
                  .arg(rec.label.isEmpty() ? rec.id : rec.label));
}

bool MainWindow::restoreSession() {
    updateRecentMenu();
    const paper::SessionState state = m_sessions.loadState();
    if (state.lastFile.isEmpty() || !QFileInfo::exists(state.lastFile)) return false;
    if (!openFileQuiet(state.lastFile)) return false;

    const paper::DocumentSnapshot snap = m_sessions.loadSnapshot(state.lastFile);
    if (!m_sessions.snapshotIsNewerThanFile(snap) || snap.source == activeModel()->source()) {
        return true;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("恢复未保存内容"),
        QStringLiteral("检测到 %1 的自动保存快照（%2）。\n是否恢复未保存的修改？")
            .arg(QFileInfo(state.lastFile).fileName())
            .arg(QDateTime::fromMSecsSinceEpoch(snap.timestampMs).toString(
                QStringLiteral("MM-dd HH:mm:ss"))),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer != QMessageBox::Yes) return true;

    activeModel()->replaceAll(snap.source, QStringLiteral("recover-autosave"));
    m_sourceEditor->setSourceSilently(snap.source);
    m_visualEditor->renderProjection();
    if (snap.mode == QStringLiteral("visual")) {
        activeController()->switchToVisual(qBound(0, snap.cursorPos, snap.source.size()));
        m_visualEditor->renderProjection();
        m_actVisual->setChecked(true);
        m_actSource->setChecked(false);
    } else {
        QTextCursor c = m_sourceEditor->textCursor();
        c.setPosition(qBound(0, snap.cursorPos, snap.source.size()));
        m_sourceEditor->setTextCursor(c);
    }
    markDirty();
    setStatus(QStringLiteral("已恢复自动保存的快照"));
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (m_compileCancel) m_compileCancel->store(true);
    if (m_dirty && !activeModel()->source().isEmpty()) {
        m_sessions.saveSnapshot(currentSnapshot());
    }
    saveSessionState();
    const bool paperVisible = m_wordShell && m_wordShell->paperPage()
        && m_wordShell->paperPage()->isVisible();
    if (m_lastMode == 0 && m_sourceEditor->isVisible() && paperVisible
        && !m_config.comparePaneCollapsed) {
        if (m_splitter) m_userEditorSizes = m_splitter->sizes();
    }
    captureLayoutToConfig();
    saveWindowLayout();
    m_config.save();
    QMainWindow::closeEvent(e);
}

void MainWindow::syncFromSource() {
    if (m_syncing) return;
    m_syncing = true;
    paper::DocumentModel* model = activeModel();
    const int pos = m_sourceEditor->textCursor().position();
    const QString current = m_sourceEditor->toPlainText();
    if (current != model->source()) {
        model->replaceAll(current, QStringLiteral("editor-edit"));
    }
    activeController()->onSourceEdited(pos);
    m_visualEditor->renderProjection();
    m_syncing = false;
    mirrorActiveToGlobal();
    refreshAllPanels();
}

void MainWindow::onSourceTextChanged(int cursorPos) {
    if (m_syncing) return;
    syncFromSource();
    if (m_activeDocHost && m_activeDocHost->session()) {
        m_activeDocHost->session()->setDirty(true);
        if (m_workspace) {
            m_workspace->updateDirty(m_activeDocHost->session()->id(), true);
        }
    }
    markDirty();
    Q_UNUSED(cursorPos);
}

void MainWindow::onViewActivated() {
    const int srcPos = m_visualEditor->viewCursorToSource();
    m_sourceEditor->setSourceSilently(activeModel()->source());
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(qMin(srcPos, activeModel()->source().size()));
    m_sourceEditor->setTextCursor(c);
}

void MainWindow::switchToSourceMode() {
    setViewMode(0);
}

void MainWindow::switchToVisualMode() {
    setViewMode(1);
}

void MainWindow::syncModeActions() {
    if (!m_actSource || !m_actVisual) return;
    // 按钮状态永远由 m_lastMode 派生，绝不反过来当作状态源。
    const QSignalBlocker b1(m_actSource), b2(m_actVisual);
    m_actSource->setChecked(m_lastMode == 0);
    m_actVisual->setChecked(m_lastMode == 1);
    if (m_ribbonBar) {
        if (auto* a = m_ribbonBar->action(QStringLiteral("viewSource"))) {
            const QSignalBlocker b(a);
            a->setChecked(m_lastMode == 0);
        }
        if (auto* a = m_ribbonBar->action(QStringLiteral("viewVisual"))) {
            const QSignalBlocker b(a);
            a->setChecked(m_lastMode == 1);
        }
    }
}

void MainWindow::ensureShellMatchesMode() {
    // P1-9：按钮显示「代码模式」而界面仍是 Word 外壳，此后两次点击都无效、只能重启。
    // 这里做一次自愈：若中央控件不是当前模式对应的外壳，就强制切回来。
    if (m_activeDocHost || !m_modeHost) return;
    // 开始页不是外壳，不能在这里被「自愈」掉；用户点击新建/打开时才会离开。
    if (m_welcomePage && centralWidget() == m_welcomePage) return;
    paper::IUiShell* shell = m_modeHost->shell(m_lastMode);
    if (!shell || !shell->rootWidget()) return;
    if (centralWidget() == shell->rootWidget()) return;
    m_modeHost->switchTo(m_lastMode);
    if (centralWidget() != shell->rootWidget()) setCentralWidget(shell->rootWidget());
}

void MainWindow::setViewMode(int mode, bool force) {
    mode = qBound(0, mode, 1);
    // 开始页上没有文档：点击模式按钮视为「进入编辑器」，先把它收起来。
    if (m_welcomePage && centralWidget() == m_welcomePage) {
        takeCentralWidget();
        m_welcomePage->setParent(this);
        m_welcomePage->hide();
        if (m_latexShell) m_latexShell->saveLayout(m_config);
        if (m_wordShell) m_wordShell->saveLayout(m_config);
        if (m_modeHost) m_modeHost->switchTo(mode);
        m_lastMode = mode;
        syncModeActions();
        return;
    }
    if (!force && mode == m_lastMode) {
        // 即使模式没变也做一次一致性校验：既修复失同步，也让按钮状态永远正确。
        ensureShellMatchesMode();
        syncModeActions();
        return;
    }
    const QSignalBlocker b1(m_actSource), b2(m_actVisual), b3(m_actToggleCompare);

    // 三种布局（代码模式三栏 / 代码模式双栏 / 排版模式）各自记住自己的分栏尺寸：
    // 切出前把当前壳的尺寸写回配置，切入后按目标壳自己的记录恢复，
    // 避免「在排版模式拉窄导航栏，切回代码模式后源码编辑器也跟着变窄」。
    if (m_latexShell) m_latexShell->saveLayout(m_config);
    if (m_wordShell) m_wordShell->saveLayout(m_config);

    // 切出旧壳前保存各自布局；任务文档使用自己的 Shell 栈。
    if (m_activeDocHost) {
        m_activeDocHost->setMode(mode);
    } else if (m_modeHost) {
        if (paper::IUiShell* old = m_modeHost->shell(m_lastMode)) old->onDeactivated();
        m_modeHost->switchTo(mode);
    }
    m_lastMode = mode;
    if (!m_activeDocHost) {
        if (mode == 0 && m_latexShell) m_latexShell->restoreLayout(m_config);
        else if (mode == 1 && m_wordShell) m_wordShell->restoreLayout(m_config);
    }
    syncModeActions();
    if (m_ribbonBar) {
        m_ribbonBar->setSourceMode(false);
        if (auto* a = m_ribbonBar->action(QStringLiteral("viewToggleCompare"))) {
            const QSignalBlocker b(a);
            a->setVisible(false); // v5.3 对照窗格已拆除
        }
    }

    // 光标上下文映射：源码光标 ↔ 可视化投影光标。
    if (mode == 0) {
        const int viewPos = m_visualEditor->viewCursorToSource();
        const int srcPos = activeController()->switchToSource(viewPos);
        QTextCursor c = m_sourceEditor->textCursor();
        c.setPosition(qMin(srcPos, activeModel()->source().size()));
        m_sourceEditor->setTextCursor(c);
        if (m_latexShell) m_latexShell->editor()->setFocus();
        refreshOutlines();
    } else {
        if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();
        const int srcPos = m_sourceEditor->textCursor().position();
        const int projPos = activeController()->switchToVisual(srcPos);
        m_visualEditor->renderProjection(projPos);
        if (m_wordShell) m_wordShell->editor()->setFocus();
        refreshOutlines();
    }
    captureLayoutToConfig();
    syncStatusPrefix(m_lastStatusText);
}

void MainWindow::onToggleComparePane() {
    // v5.5：旧「对照窗格」入口 repurpose 为当前节点源码对照。
    onShowInSource();
}

void MainWindow::applyPdfPanePlacement() {
    if (!m_pdfPreview || !m_latexShell || !m_sideTabs) return;
    const bool tri = (m_lastMode == 0 && m_actTriPane && m_actTriPane->isChecked());
    if (tri) {
        m_latexShell->setPdfPane(m_pdfPreview);
    } else {
        if (m_sideTabs->indexOf(m_pdfPreview) < 0) {
            m_sideTabs->insertTab(qMin(1, m_sideTabs->count()), m_pdfPreview,
                                  QStringLiteral("PDF 预览"));
        }
    }
    syncSidePanelActions();
}

void MainWindow::onToggleTriPane(bool on) {
    m_config.latexTriPaneEnabled = on;
    applyPdfPanePlacement();
    captureLayoutToConfig();
    setStatus(on ? QStringLiteral("已启用源码 + PDF 分屏")
                 : QStringLiteral("已关闭源码 + PDF 分屏，PDF 回到侧边面板"));
}

void MainWindow::ensureTaskWorkbench() {
    if (m_taskDock) return;
    const QString dataDir = paper::apppaths::configDir();
    QDir().mkpath(dataDir);

    m_taskStore = new paper::task::TaskStore(
        QDir(dataDir).absoluteFilePath(QStringLiteral("tasks.db")));
    if (!m_taskStore->open()) {
        setStatus(QStringLiteral("任务库打开失败：") + m_taskStore->errorString());
    }
    m_sessionRegistry = new paper::task::SessionRegistry();

    m_workspace = new paper::WorkspaceWidget(m_sessionRegistry, m_taskStore);
    m_taskBoard = new paper::TaskBoardWidget();
    connect(m_taskBoard, &paper::TaskBoardWidget::taskStatusChanged,
            this, &MainWindow::onTaskStatusChanged);
    connect(m_taskBoard, &paper::TaskBoardWidget::taskOpenDocuments,
            this, &MainWindow::onTaskOpenDocuments);
    connect(m_workspace, &paper::WorkspaceWidget::documentActivated,
            this, &MainWindow::onWorkspaceDocumentActivated);

    auto* host = new QWidget();
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* splitter = new QSplitter(Qt::Vertical, host);
    splitter->addWidget(m_workspace);
    splitter->addWidget(m_taskBoard);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    layout->addWidget(splitter);

    m_taskDock = new QDockWidget(QStringLiteral("任务工作台"), this);
    m_taskDock->setObjectName(QStringLiteral("taskWorkbenchDock"));
    m_taskDock->setWidget(host);
    addDockWidget(Qt::BottomDockWidgetArea, m_taskDock);
    m_taskDock->hide();
    refreshTaskWorkbench();
}

void MainWindow::refreshTaskWorkbench() {
    if (!m_taskBoard || !m_taskStore) return;
    m_taskBoard->setTasks(m_taskStore->tasks());
    m_taskBoard->setDocuments(m_taskStore->documents());
}

void MainWindow::onToggleTaskWorkbench(bool on) {
    if (on) ensureTaskWorkbench();
    if (m_taskDock) m_taskDock->setVisible(on);
    if (!on && m_activeDocHost) showDocumentHost(nullptr);
}

void MainWindow::onTaskStatusChanged(int taskId, const QString& status) {
    if (!m_taskStore || !m_taskStore->setStatus(taskId, status)) {
        setStatus(QStringLiteral("任务状态更新失败：") + m_taskStore->errorString());
        return;
    }
    m_taskStore->recordActivity(taskId, QStringLiteral("status"), status);
    setStatus(QStringLiteral("任务状态已更新为 ") + status);
}

void MainWindow::onTaskOpenDocuments(const QStringList& paths) {
    if (!m_sessionRegistry || !m_workspace) return;
    paper::task::DocumentSession* last = nullptr;
    for (const QString& path : paths) {
        if (path.isEmpty()) continue;
        QString error;
        paper::task::DocumentSession* session = m_sessionRegistry->open(path, &error);
        if (!session) {
            setStatus(QStringLiteral("打开任务文档失败：") + error);
            continue;
        }
        m_workspace->addSession(session);
        last = session;
        if (m_taskStore && m_taskStore->findDocumentByPath(path).id == 0) {
            paper::task::DocumentRecord record;
            record.path = path;
            record.kind = session->kind();
            record.title = session->displayName();
            m_taskStore->createDocument(record);
        }
    }
    if (last) activateDocumentSession(last->id());
    refreshTaskWorkbench();
}

void MainWindow::onWorkspaceDocumentActivated(const QString& docId) {
    bool ok = false;
    const int id = docId.toInt(&ok);
    if (ok) activateDocumentSession(id);
}

paper::DocumentModel* MainWindow::activeModel() const {
    return (m_activeDocHost && m_activeDocHost->model())
        ? m_activeDocHost->model()
        : const_cast<paper::DocumentModel*>(&m_model);
}

paper::BiProjectionController* MainWindow::activeController() const {
    return (m_activeDocHost && m_activeDocHost->controller())
        ? m_activeDocHost->controller()
        : const_cast<paper::BiProjectionController*>(&m_controller);
}

void MainWindow::mirrorActiveToGlobal() {
    if (!m_activeDocHost || !m_activeDocHost->model()) return;
    const QString source = m_activeDocHost->model()->source();
    if (m_model.source() != source) {
        m_model.replaceAll(source, QStringLiteral("task-mirror"));
    }
}

void MainWindow::showDocumentHost(paper::DocumentEditorHost* host) {
    if (host == m_activeDocHost && host != nullptr) return;

    QWidget* oldCentral = takeCentralWidget();
    if (oldCentral) {
        oldCentral->setParent(this);
        oldCentral->hide();
    }

    if (host) {
        m_activeDocHost = host;
        m_sourceEditor = host->sourceEditor();
        m_visualEditor = host->visualEditor();
        m_latexShell = host->latexShell();
        m_wordShell = host->wordShell();
        host->attachRibbon(m_ribbonBar);
        host->applyConfig(m_config);
        host->rootWidget()->setParent(this);
        setCentralWidget(host->rootWidget());
        host->rootWidget()->show();
        host->setMode(m_lastMode);
    } else {
        m_activeDocHost = nullptr;
        m_sourceEditor = m_primarySourceEditor;
        m_visualEditor = m_primaryVisualEditor;
        m_latexShell = m_primaryLatexShell;
        m_wordShell = m_primaryWordShell;
        if (m_wordShell) m_wordShell->attachRibbon(m_ribbonBar);
        if (m_modeHost) m_modeHost->switchTo(m_lastMode);
    }
    applyPdfPanePlacement();
    refreshAllPanels();
}

void MainWindow::connectDocumentHost(paper::DocumentEditorHost* host, int docId) {
    if (!host) return;
    connect(host, &paper::DocumentEditorHost::sourceChanged,
            this, &MainWindow::onSourceTextChanged);
    connect(host, &paper::DocumentEditorHost::viewActivated,
            this, &MainWindow::onViewActivated);
    connect(host, &paper::DocumentEditorHost::visualSourceEdited,
            this, [this, host, docId](int sourcePos) {
                if (m_activeDocHost != host) return;
                mirrorActiveToGlobal();
                m_sourceEditor->setSourceSilently(host->model()->source());
                if (sourcePos >= 0) {
                    QTextCursor c = m_sourceEditor->textCursor();
                    c.setPosition(qMin(sourcePos, host->model()->source().size()));
                    m_sourceEditor->setTextCursor(c);
                }
                if (host->session()) host->session()->setDirty(true);
                if (m_workspace) m_workspace->updateDirty(docId, true);
                markDirty();
                onHealthCheck();
                refreshAllPanels();
            });
    connect(host, &paper::DocumentEditorHost::nodeSelected,
            this, &MainWindow::onVisualNodeSelected);
    connect(host, &paper::DocumentEditorHost::messageRequested,
            this, &MainWindow::onVisualMessage);
    connect(host, &paper::DocumentEditorHost::showInSourceRequested,
            this, &MainWindow::onShowNodeInSource);
    connect(host, &paper::DocumentEditorHost::citationHover,
            this, &MainWindow::onCitationHover);
    connect(host, &paper::DocumentEditorHost::citationHoverEnd,
            this, &MainWindow::onCitationHoverEnd);
    connect(host, &paper::DocumentEditorHost::editRequested,
            this, &MainWindow::onVisualEditRequested);
    connect(host, &paper::DocumentEditorHost::insertRequested,
            this, &MainWindow::onVisualInsertRequested);
    connect(host, &paper::DocumentEditorHost::undoRequested,
            this, &MainWindow::onUndo);
    connect(host, &paper::DocumentEditorHost::redoRequested,
            this, &MainWindow::onRedo);
    connect(host, &paper::DocumentEditorHost::insertTableRequested,
            this, &MainWindow::onInsertTable);
    connect(host, &paper::DocumentEditorHost::insertImageRequested,
            this, &MainWindow::onInsertImage);
    connect(host, &paper::DocumentEditorHost::insertCitationRequested,
            this, &MainWindow::onVisualInsertCitation);
    connect(host, &paper::DocumentEditorHost::modeChanged,
            this, [this](int mode) {
                m_lastMode = qBound(0, mode, 1);
                syncModeActions();
                updateModeLabel();
            });

    if (host->latexShell() && host->latexShell()->outline()) {
        connect(host->latexShell()->outline(), &paper::ChapterOutline::nodeActivated,
                this, &MainWindow::onOutlineActivated);
        connect(host->latexShell()->outline(), &paper::ChapterOutline::lineActivated,
                this, &MainWindow::onCompileErrorActivated);
    }
    if (host->wordShell()) {
        if (host->wordShell()->outline()) {
            connect(host->wordShell()->outline(), &paper::ChapterOutline::nodeActivated,
                    this, &MainWindow::onOutlineActivated);
            connect(host->wordShell()->outline(), &paper::ChapterOutline::lineActivated,
                    this, &MainWindow::onCompileErrorActivated);
        }
        if (host->wordShell()->findReplaceBar()) {
            auto* bar = host->wordShell()->findReplaceBar();
            connect(bar, &paper::FindReplaceBar::findRequested,
                    this, &MainWindow::onVisualFindRequested);
            connect(bar, &paper::FindReplaceBar::replaceRequested,
                    this, &MainWindow::onVisualReplaceRequested);
            connect(bar, &paper::FindReplaceBar::replaceAllRequested,
                    this, &MainWindow::onVisualReplaceAllRequested);
        }
    }
}

void MainWindow::activateDocumentSession(int docId) {
    if (!m_sessionRegistry) return;
    paper::task::DocumentSession* session = m_sessionRegistry->session(docId);
    if (!session) return;
    m_sessionRegistry->setActive(docId);

    paper::DocumentEditorHost* host = m_docHosts.value(docId, nullptr);
    if (!host) {
        host = new paper::DocumentEditorHost(session, this);
        m_docHosts.insert(docId, host);
        connectDocumentHost(host, docId);
    }
    showDocumentHost(host);

    m_currentFile = session->path();
    m_libraryManager.setProjectFile(session->path());
    applyLibraryScope();
    m_model.replaceAll(session->source(), QStringLiteral("task-switch"));
    m_dirty = session->isDirty();
    updateTitle();
    if (m_workspace) m_workspace->updateDirty(docId, session->isDirty());
    refreshAllPanels();
    onHealthCheck();
    setStatus(QStringLiteral("已切换任务文档：") + session->displayName());
}

void MainWindow::onCompareDocument() {
    if (!m_config.enableRevisionCompare) {
        setStatus(QStringLiteral("文档比较已在设置中关闭"));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择与当前文档比较的 .tex"), QString(),
        QStringLiteral("LaTeX 文档 (*.tex);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStatus(QStringLiteral("无法读取比较文档"));
        return;
    }
    const QString other = QString::fromUtf8(file.readAll());
    paper::RevisionDialog dialog(activeModel()->source(), other, this);
    if (dialog.exec() != QDialog::Accepted) return;
    if (!dialog.hasChanges()) {
        setStatus(QStringLiteral("两份文档没有差异"));
        return;
    }
    const QString merged = dialog.mergedResult();
    if (merged == activeModel()->source()) {
        setStatus(QStringLiteral("未接受任何差异块"));
        return;
    }
    activeModel()->replaceAll(merged, QStringLiteral("accept-revision"));
    m_sourceEditor->setSourceSilently(merged);
    m_visualEditor->renderProjection();
    markDirty();
    onHealthCheck();
    refreshAllPanels();
    setStatus(QStringLiteral("已应用文档比较结果（可撤销）"));
}

void MainWindow::onTrackChanges() {
    paper::DocumentModel* model = activeModel();
    if (!model) {
        setStatus(QStringLiteral("请先打开一篇文档"));
        return;
    }
    const QStringList actions = {
        QStringLiteral("标记选中文本为插入"),
        QStringLiteral("标记选中文本为删除"),
        QStringLiteral("接受修订"),
        QStringLiteral("拒绝修订")
    };
    bool ok = false;
    const QString action = QInputDialog::getItem(this, QStringLiteral("修订标记（写回 .tex）"),
        QStringLiteral("操作"), actions, 0, false, &ok);
    if (!ok || action.isEmpty()) return;

    const QString source = model->source();
    const QVector<paper::RevisionMark> marks = paper::RevisionCodec::parse(source);

    if (action == QStringLiteral("接受修订") || action == QStringLiteral("拒绝修订")) {
        if (marks.isEmpty()) {
            setStatus(QStringLiteral("当前文档没有修订标记"));
            return;
        }
        QStringList ids;
        for (const paper::RevisionMark& m : marks) {
            ids.append(QStringLiteral("%1 — %2 (%3)").arg(m.id,
                m.kind == paper::RevisionMark::Kind::Insert ? QStringLiteral("插入") : QStringLiteral("删除"),
                m.text.left(24)));
        }
        const QString picked = QInputDialog::getItem(this, QStringLiteral("修订标记"),
            QStringLiteral("选择修订"), ids, 0, false, &ok);
        if (!ok || picked.isEmpty()) return;
        const QString id = picked.section(QStringLiteral(" — "), 0, 0);
        const paper::RevisionEdit edit = action == QStringLiteral("接受修订")
            ? paper::RevisionCodec::accept(source, id) : paper::RevisionCodec::reject(source, id);
        if (!edit.valid) {
            setStatus(QStringLiteral("未找到该修订"));
            return;
        }
        model->applyEdit(edit.pos, edit.removed, edit.inserted, edit.label);
    } else {
        const QString fragment = QInputDialog::getText(this, QStringLiteral("修订标记"),
            QStringLiteral("要标记的文本"), QLineEdit::Normal, QString(), &ok);
        if (!ok || fragment.isEmpty()) return;
        const int pos = source.indexOf(fragment);
        if (pos < 0) {
            setStatus(QStringLiteral("文档中没有找到该文本"));
            return;
        }
        const QString author = QInputDialog::getText(this, QStringLiteral("修订标记"),
            QStringLiteral("作者"), QLineEdit::Normal, QStringLiteral("me"), &ok);
        if (!ok) return;
        const QString id = paper::RevisionCodec::newId(author);
        const paper::RevisionEdit edit = action == QStringLiteral("标记选中文本为插入")
            ? paper::RevisionCodec::markInsert(source, pos, fragment, id, author)
            : paper::RevisionCodec::markDelete(source, pos, fragment.size(), id, author);
        if (!edit.valid) {
            setStatus(QStringLiteral("修订标记创建失败"));
            return;
        }
        model->applyEdit(edit.pos, edit.removed, edit.inserted, edit.label);
    }

    const QString updated = model->source();
    m_sourceEditor->setSourceSilently(updated);
    m_visualEditor->renderProjection();
    markDirty();
    refreshAllPanels();
    setStatus(QStringLiteral("修订已写回源码，可撤销"));
}

void MainWindow::onChangePageMargins() {
    static const QStringList presets = {
        QStringLiteral("窄 · 1.27 cm"), QStringLiteral("标准 · 2.54 cm"),
        QStringLiteral("宽 · 3.18 cm"), QStringLiteral("自定义…")};
    bool ok = false;
    const QString picked = QInputDialog::getItem(this, QStringLiteral("页边距"),
                                                 QStringLiteral("选择页边距"), presets, 1, false, &ok);
    if (!ok || picked.isEmpty()) return;
    double cm = m_config.pageMarginCm;
    if (picked == presets.at(0)) cm = 1.27;
    else if (picked == presets.at(1)) cm = 2.54;
    else if (picked == presets.at(2)) cm = 3.18;
    else {
        cm = QInputDialog::getDouble(this, QStringLiteral("自定义页边距"),
                                     QStringLiteral("四边页边距（cm）"), cm, 0.5, 6.0, 2, &ok);
        if (!ok) return;
    }

    m_config.pageMarginCm = cm;
    m_config.save();
    if (m_wordShell && m_wordShell->paperPage()) {
        m_wordShell->paperPage()->setContentMargin(qRound(cm * 38));
    }

    QString src = activeModel()->source();
    const QString geom = QStringLiteral("\\geometry{paper=a4paper,margin=%1cm}")
                             .arg(cm, 0, 'f', 2);
    const QRegularExpression re(QStringLiteral("\\\\geometry\\s*\\{[^}]*\\}"));
    if (src.contains(re)) src.replace(re, geom);
    else {
        int at = src.indexOf(QStringLiteral("\\begin{document}"));
        if (at < 0) at = src.indexOf(QChar('\n'));
        if (at < 0) at = src.size();
        else if (src.at(at) == QChar('\n')) ++at;
        src.insert(at, geom + QChar('\n'));
    }
    if (!src.contains(QStringLiteral("\\usepackage{geometry}"))) {
        int at = src.indexOf(QChar('\n'));
        src.insert(at < 0 ? 0 : at + 1, QStringLiteral("\\usepackage{geometry}\n"));
    }
    if (src != activeModel()->source()) {
        activeModel()->replaceAll(src, QStringLiteral("page-margins"));
        m_sourceEditor->setSourceSilently(src);
        m_visualEditor->renderProjection();
        markDirty();
        refreshAllPanels();
    }
    setStatus(QStringLiteral("页边距已设为 %1 cm（可撤销）").arg(cm, 0, 'f', 2));
}

void MainWindow::applyLayoutFromConfig() {
    const QStringList parts = m_config.editorSplitRatio.split(QLatin1Char(':'));
    if (parts.size() == 2) {
        const int a = parts.at(0).toInt();
        const int b = parts.at(1).toInt();
        if (a > 0 && b > 0) m_userEditorSizes = {a, b};
    }
    const int width = qBound(320, m_config.sideDockWidth, 2000);
    resizeDocks({m_sideDock}, {width}, Qt::Horizontal);
    if (m_latexShell) m_latexShell->restoreLayout(m_config);
    if (m_wordShell) m_wordShell->restoreLayout(m_config);
    const int mode = qBound(0, m_config.viewMode, 1);
    m_lastMode = mode;
    setViewMode(mode, true); // force：即便模式未变也要完整走一次切换（焦点、光标映射）
    applyPdfPanePlacement();
}

void MainWindow::captureLayoutToConfig() {
    if (m_latexShell) m_latexShell->saveLayout(m_config);
    if (m_wordShell) m_wordShell->saveLayout(m_config);
    m_config.latexTriPaneEnabled = m_actTriPane && m_actTriPane->isChecked();
    m_config.viewMode = m_lastMode;
    if (m_sideDock && m_sideDock->isVisible()) {
        m_config.sideDockWidth = m_sideDock->width();
    }
}

void MainWindow::updateFormatToolbarState() {
    if (!m_visualEditor || !m_ribbonBar) return;
    int srcPos = 0;
    int srcLen = 0;
    if (!m_visualEditor->viewSelectionToSource(&srcPos, &srcLen)) return;

    QAction* bold = m_ribbonBar->action(QStringLiteral("formatBold"));
    QAction* italic = m_ribbonBar->action(QStringLiteral("formatItalic"));
    QAction* underline = m_ribbonBar->action(QStringLiteral("formatUnderline"));
    QAction* alignLeft = m_ribbonBar->action(QStringLiteral("formatAlignLeft"));
    QAction* alignCenter = m_ribbonBar->action(QStringLiteral("formatAlignCenter"));
    QAction* alignRight = m_ribbonBar->action(QStringLiteral("formatAlignRight"));
    QAction* bullet = m_ribbonBar->action(QStringLiteral("formatListBullet"));
    QAction* number = m_ribbonBar->action(QStringLiteral("formatListNumber"));
    QComboBox* styleCombo = m_ribbonBar->comboBox(QStringLiteral("formatStyleCombo"));
    if (!bold || !italic || !underline || !alignLeft || !alignCenter || !alignRight
        || !bullet || !number || !styleCombo) return;

    const QSignalBlocker b1(bold), b2(italic), b3(underline), b4(alignLeft),
        b5(alignCenter), b6(alignRight), b7(bullet), b8(number), b9(styleCombo);
    const QString src = activeModel()->source();
    bold->setChecked(paper::FormatCommands::inlineState(
                         src, srcPos, srcLen, QStringLiteral("textbf")) == paper::Tri::On);
    italic->setChecked(paper::FormatCommands::inlineState(
                           src, srcPos, srcLen, QStringLiteral("emph")) == paper::Tri::On);
    underline->setChecked(paper::FormatCommands::inlineState(
                              src, srcPos, srcLen, QStringLiteral("underline")) == paper::Tri::On);

    const QPair<int, int> pr = paper::FormatCommands::paragraphRange(src, srcPos);
    const QString line = src.mid(pr.first, pr.second - pr.first);
    alignCenter->setChecked(line.contains(QStringLiteral("\\begin{center}")));
    alignLeft->setChecked(line.contains(QStringLiteral("\\begin{flushleft}")));
    alignRight->setChecked(line.contains(QStringLiteral("\\begin{flushright}")));
    bullet->setChecked(line.contains(QStringLiteral("\\begin{itemize}")));
    number->setChecked(line.contains(QStringLiteral("\\begin{enumerate}")));

    int style = 0;
    if (line.contains(QStringLiteral("\\section{"))) style = 1;
    else if (line.contains(QStringLiteral("\\subsection{"))) style = 2;
    else if (line.contains(QStringLiteral("\\subsubsection{"))) style = 3;
    if (styleCombo->currentIndex() != style) styleCombo->setCurrentIndex(style);
}

void MainWindow::onFormatColor() {
    const QColor color = QColorDialog::getColor(QColor(QStringLiteral("#1D4ED8")), this,
                                                QStringLiteral("字体颜色"));
    if (!color.isValid()) return;
    m_visualEditor->applyFormat(paper::VisualEditor::FormatKind::Color, color.name().mid(1));
}

void MainWindow::onVisualInsertCitation() {
    if (m_sideDock) m_sideDock->show();
    if (m_sideTabs) m_sideTabs->setCurrentIndex(0);
    if (m_bibPanel) {
        m_bibPanel->refreshLocal();
        m_bibPanel->setFocus();
    }
    setStatus(QStringLiteral("请在文献面板选择条目并点击“插入引用”，引用将插入当前可视化光标处"));
}

void MainWindow::onInsertTable() {
    bool ok = false;
    const int rows = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                          QStringLiteral("行数："), 3, 1, 30, 1, &ok);
    if (!ok) return;
    const int cols = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                          QStringLiteral("列数："), 3, 1, 10, 1, &ok);
    if (!ok) return;
    const QString spec(cols, QLatin1Char('l'));
    QString snippet = QLatin1Char('\\') + QStringLiteral("begin{tabular}{") + spec +
                      QLatin1Char('}') + QChar('\n') + QLatin1Char('\\') +
                      QStringLiteral("hline") + QChar('\n');
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            snippet += QStringLiteral("内容 ") + QString::number(r + 1) + QLatin1Char('-') +
                       QString::number(c + 1);
            if (c + 1 < cols) snippet += QStringLiteral(" & ");
        }
        snippet += QStringLiteral(" \\\\") + QChar('\n') + QLatin1Char('\\') +
                   QStringLiteral("hline") + QChar('\n');
    }
    snippet += QLatin1Char('\\') + QStringLiteral("end{tabular}");
    m_visualEditor->insertLatexSnippet(snippet);
}

void MainWindow::onInsertImage() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("插入图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.pdf);;所有文件 (*.*)"));
    if (path.isEmpty()) return;

    QString source = activeModel()->source();
    if (!source.contains(QStringLiteral("\\usepackage{graphicx}"))) {
        const int newline = source.indexOf(QChar('\n'));
        const int at = newline < 0 ? 0 : newline + 1;
        source.insert(at, QStringLiteral("\\usepackage{graphicx}\n"));
        activeModel()->replaceAll(source, QStringLiteral("add-graphicx"));
        m_sourceEditor->setSourceSilently(source);
        m_visualEditor->renderProjection();
    }
    const QString snippet = QLatin1Char('\\') + QStringLiteral("includegraphics[width=0.8\\textwidth]{") +
                            path + QLatin1Char('}');
    m_visualEditor->insertLatexSnippet(snippet);
}

namespace {

/** 把剪贴板命令分发给当前编辑控件（QTextEdit / QPlainTextEdit / QLineEdit）。 */
bool dispatchClipboard(QWidget* target, const QString& command)
{
    if (!target) return false;
    if (auto* edit = qobject_cast<QTextEdit*>(target)) {
        if (command == QLatin1String("cut")) edit->cut();
        else if (command == QLatin1String("copy")) edit->copy();
        else if (command == QLatin1String("paste")) edit->paste();
        else if (command == QLatin1String("selectAll")) edit->selectAll();
        else return false;
        return true;
    }
    if (auto* plain = qobject_cast<QPlainTextEdit*>(target)) {
        if (command == QLatin1String("cut")) plain->cut();
        else if (command == QLatin1String("copy")) plain->copy();
        else if (command == QLatin1String("paste")) plain->paste();
        else if (command == QLatin1String("selectAll")) plain->selectAll();
        else return false;
        return true;
    }
    if (auto* line = qobject_cast<QLineEdit*>(target)) {
        if (command == QLatin1String("cut")) line->cut();
        else if (command == QLatin1String("copy")) line->copy();
        else if (command == QLatin1String("paste")) line->paste();
        else if (command == QLatin1String("selectAll")) line->selectAll();
        else return false;
        return true;
    }
    return false;
}

} // namespace

QWidget* MainWindow::activeTextTarget() const {
    // 优先当前焦点；焦点不在编辑控件上时，按当前模式回退到对应编辑器，
    // 保证菜单命令在两种模式下都命中用户想操作的那份文本。
    QWidget* focus = QApplication::focusWidget();
    for (QWidget* w = focus; w; w = w->parentWidget()) {
        if (qobject_cast<QTextEdit*>(w) || qobject_cast<QPlainTextEdit*>(w)
            || qobject_cast<QLineEdit*>(w)) {
            return w;
        }
    }
    if (m_lastMode == 1 && m_visualEditor) return m_visualEditor;
    if (m_sourceEditor) return m_sourceEditor;
    return nullptr;
}

void MainWindow::addClipboardActions(QMenu* menu) {
    struct Item {
        QString text;
        QString command;
        QString objectName;
        QKeySequence key;
    };
    const QList<Item> items = {
        {QStringLiteral("剪切"), QStringLiteral("cut"),
         QStringLiteral("editCutAction"), QKeySequence::Cut},
        {QStringLiteral("复制"), QStringLiteral("copy"),
         QStringLiteral("editCopyAction"), QKeySequence::Copy},
        {QStringLiteral("粘贴"), QStringLiteral("paste"),
         QStringLiteral("editPasteAction"), QKeySequence::Paste},
        {QStringLiteral("全选"), QStringLiteral("selectAll"),
         QStringLiteral("editSelectAllAction"), QKeySequence::SelectAll},
    };
    for (const Item& item : items) {
        QAction* action = menu->addAction(item.text);
        action->setObjectName(item.objectName);
        action->setShortcut(item.key);
        connect(action, &QAction::triggered, this, [this, command = item.command]() {
            if (dispatchClipboard(activeTextTarget(), command)) return;
            if (dispatchClipboard(QApplication::focusWidget(), command)) return;
            setStatus(QStringLiteral("当前没有可编辑的文本框"));
        });
    }
}

bool MainWindow::welcomeEnabled() const {
    QSettings settings(paper::apppaths::settingsFile(), QSettings::IniFormat);
    return settings.value(QStringLiteral("ui/showWelcomeOnStart"), true).toBool();
}

void MainWindow::showWelcomePage() {
    if (m_activeDocHost) return;
    if (!m_welcomePage) {
        m_welcomePage = new paper::WelcomePage(welcomeEnabled(), this);
        connect(m_welcomePage, &paper::WelcomePage::newDocumentRequested, this, [this]() {
            hideWelcomePage();
            onNewDocument();
        });
        connect(m_welcomePage, &paper::WelcomePage::openFileRequested,
                this, &MainWindow::onOpenFile);
        connect(m_welcomePage, &paper::WelcomePage::newFromTemplateRequested, this, [this]() {
            hideWelcomePage();
            onNewDocument();
            onTemplateStyle();
        });
        connect(m_welcomePage, &paper::WelcomePage::openSampleRequested, this, [this]() {
            hideWelcomePage();
            loadSampleDocument();
        });
        connect(m_welcomePage, &paper::WelcomePage::openRecentRequested, this,
                [this](const QString& path) {
                    hideWelcomePage();
                    if (!openFileQuiet(path)) {
                        QMessageBox::warning(this, QStringLiteral("打开失败"),
                                             QStringLiteral("文件不存在或无法读取：\n") + path);
                        showWelcomePage();
                    }
                });
        connect(m_welcomePage, &paper::WelcomePage::engineCheckRequested,
                this, &MainWindow::openEngineCheck);
        connect(m_welcomePage, &paper::WelcomePage::showOnStartupChanged, this, [](bool show) {
            QSettings settings(paper::apppaths::settingsFile(), QSettings::IniFormat);
            settings.setValue(QStringLiteral("ui/showWelcomeOnStart"), show);
            settings.sync();
        });
    }

    m_welcomePage->setRecentFiles(m_sessions.loadState().recents);
    refreshWelcomeEngineStatus();

    // 开始页不需要文献/PDF 侧栏与任务台：首次启动时它们既空又占掉近半屏。
    // 只记录第一次进入时的状态，离开开始页再恢复。
    if (centralWidget() != m_welcomePage) {
        m_sideDockBeforeWelcome = m_sideDock && m_sideDock->isVisible();
        m_taskDockBeforeWelcome = m_taskDock && m_taskDock->isVisible();
    }
    if (m_sideDock) m_sideDock->hide();
    if (m_taskDock) m_taskDock->hide();

    // 直接 setCentralWidget 会销毁旧中央控件；必须先 take 出来再隐藏，
    // 两套 Shell 的所有权仍在 ModeHost，切回时可直接复用。
    QWidget* old = takeCentralWidget();
    if (old && old != m_welcomePage) {
        old->setParent(this);
        old->hide();
    }
    m_welcomePage->setParent(this);
    setCentralWidget(m_welcomePage);
    m_welcomePage->show();
    setWindowTitle(QStringLiteral("Thesium %1 · 开始")
                       .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::hideWelcomePage() {
    if (!m_welcomePage || centralWidget() != m_welcomePage) return;
    takeCentralWidget();
    m_welcomePage->setParent(this);
    m_welcomePage->hide();
    if (m_sideDock) m_sideDock->setVisible(m_sideDockBeforeWelcome);
    if (m_taskDock) m_taskDock->setVisible(m_taskDockBeforeWelcome);
    if (m_modeHost) m_modeHost->switchTo(m_lastMode);
    syncModeActions();
    syncSidePanelActions();
}

void MainWindow::refreshWelcomeEngineStatus() {
    if (!m_welcomePage) return;
    const QString profile = m_config.engineProfile.isEmpty() ? QStringLiteral("tectonic")
                                                             : m_config.engineProfile;
    const QString resolved = resolveEngineExecutable();

    QString text;
    bool ready = true;
    if (resolved.isEmpty()) {
        ready = false;
        text = profile == QStringLiteral("tectonic")
                   ? QStringLiteral("未找到编译引擎。点击「运行引擎自检」查看原因并修复。")
                   : QStringLiteral("未找到本机 XeLaTeX。安装 TeX Live / MiKTeX 后点「运行引擎自检」。");
    } else if (profile != QStringLiteral("tectonic")) {
        const QString name = QFileInfo(resolved).completeBaseName();
        text = QStringLiteral("引擎就绪：%1（%2）。本机宏包由发行版管理，无需下载。")
                   .arg(name, QDir::toNativeSeparators(QFileInfo(resolved).absolutePath()));
    } else {
        const QString cacheDir = paper::effectiveBundleCacheDir(m_config.bundleCacheDir);
        const QDir bundles(QDir(cacheDir).absoluteFilePath(QStringLiteral("bundles")));
        const bool hasBundle = bundles.exists()
            && !bundles.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty();
        if (!QDir(cacheDir).exists()) {
            text = QStringLiteral("引擎已就绪；宏包缓存目录尚未创建，首次编译会自动创建。");
        } else if (!hasBundle) {
            text = QStringLiteral("引擎已就绪；首次编译需联网下载宏包（约 2.8 GB）。");
        } else {
            text = QStringLiteral("引擎就绪，本地已有宏包缓存，可离线编译。");
        }
    }
    m_welcomePage->setEngineStatus(ready, text);
}

void MainWindow::loadSampleDocument() {
    // 可编译的演示文档：引用 key 与种子文献库一致，打开即可走完整闭环。
    const QString demo =
        QStringLiteral("\\section{绪论}\n\n"
                       "随着深度学习的发展，\\textbf{自然语言处理}取得了显著进展。\n\n"
                       "本节讨论 $E = mc^2$ 以及公式 $x_i^2 + y_i^2 = z_i^2$。\n\n"
                       "相关研究见 \\cite{zhang2023,nature2020}，详见第 \\ref{sec:intro} 节。\n"
                       "\\label{sec:intro}\n\n"
                       "%% 未知宏降级为源码片段，无损往返\n"
                       "\\newcommand{\\mycmd}[1]{\\textbf{#1}}\n"
                       "使用 \\mycmd{测试} 验证 opaque 片段。\n");
    m_currentFile.clear();
    activeModel()->replaceAll(demo, QStringLiteral("load-sample"));
    m_sourceEditor->setSourceSilently(activeModel()->source());
    m_visualEditor->renderProjection();
    m_dirty = false;
    m_compileErrorLines.clear();
    m_lastCompilePdf.clear();
    updateTitle();
    refreshAllPanels();
    onHealthCheck();
    setStatus(QStringLiteral("已打开示例论文；可直接编辑，或用「另存为」保存为自己的文件"));
}

void MainWindow::openEngineCheck() {
    paper::EngineCheckDialog dialog(m_config, this);
    dialog.setOutputDir(buildWorkDir());
    dialog.exec();

    if (dialog.configModified()) {
        m_config = dialog.config();
        m_config.save();
        applyConfig();
    }
    if (m_welcomePage && centralWidget() == m_welcomePage) refreshWelcomeEngineStatus();
    if (dialog.openSettingsRequested()) openSettings(2);
}

void MainWindow::onNewDocument() {
    hideWelcomePage();
    if (m_activeDocHost) showDocumentHost(nullptr);
    m_currentFile.clear();
    // 空白论文骨架：能直接编译，不必先去查该写哪些宏包。
    const QString skeleton = QStringLiteral(
        "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
        "\\usepackage{amsmath,amssymb}\n"
        "\\usepackage{graphicx}\n"
        "\\usepackage{booktabs}\n"
        "\\usepackage[backend=biber,style=gb7714-2015]{biblatex}\n"
        "\\addbibresource{references.bib}\n\n"
        "\\title{未命名论文}\n"
        "\\author{}\n"
        "\\date{\\today}\n\n"
        "\\begin{document}\n"
        "\\maketitle\n\n"
        "\\section{引言}\n"
        "在这里开始写作。\n\n"
        "\\printbibliography\n"
        "\\end{document}\n");
    activeModel()->replaceAll(skeleton, QStringLiteral("new-document"));
    m_sourceEditor->setSourceSilently(activeModel()->source());
    m_visualEditor->renderProjection();
    m_dirty = false;
    m_compileErrorLines.clear();
    m_lastCompilePdf.clear();
    updateTitle();
    refreshAllPanels();
    setStatus(QStringLiteral("已新建空白论文；按 Ctrl+S 选择保存位置"));
    if (m_lastMode == 1 && m_visualEditor) m_visualEditor->setFocus();
    else if (m_sourceEditor) m_sourceEditor->setFocus();
}

void MainWindow::onCloseDocument() {
    if (m_dirty && !activeModel()->source().isEmpty()) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, QStringLiteral("关闭文档"),
            QStringLiteral("当前文档有未保存的修改，是否先保存？"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (answer == QMessageBox::Cancel) return;
        if (answer == QMessageBox::Save) {
            onSaveFile();
            if (m_dirty) return;  // 保存被取消或失败，保持文档打开
        }
    }
    if (m_activeDocHost) showDocumentHost(nullptr);
    m_currentFile.clear();
    activeModel()->replaceAll(QString(), QStringLiteral("close-document"));
    m_sourceEditor->setSourceSilently(QString());
    m_visualEditor->renderProjection();
    m_dirty = false;
    m_compileErrorLines.clear();
    updateTitle();
    refreshAllPanels();
    setStatus(QStringLiteral("文档已关闭；「文件 → 新建」可开始下一篇"));
    // 6.1.4：关闭文档后回到开始页，而不是留一个空白编辑器让人不知所措。
    if (welcomeEnabled()) showWelcomePage();
}

void MainWindow::onExportPdfCopy() {
    if (m_lastCompilePdf.isEmpty() || !QFileInfo::exists(m_lastCompilePdf)) {
        QMessageBox::information(this, QStringLiteral("导出 PDF"),
                                 QStringLiteral("还没有编译产物，请先编译（Ctrl+Return）。"));
        return;
    }
    const QString suggested = m_currentFile.isEmpty()
                                  ? QStringLiteral("未命名.pdf")
                                  : QFileInfo(m_currentFile).completeBaseName()
                                        + QStringLiteral(".pdf");
    const QString target = QFileDialog::getSaveFileName(
        this, QStringLiteral("导出 PDF 副本"), suggested,
        QStringLiteral("PDF (*.pdf);;所有文件 (*.*)"));
    if (target.isEmpty()) return;
    QFile::remove(target);
    if (!QFile::copy(m_lastCompilePdf, target)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"),
                             QStringLiteral("无法写入：") + target);
        return;
    }
    setStatus(QStringLiteral("已导出 PDF：") + QDir::toNativeSeparators(target));
}

void MainWindow::onPrintPdf() {
    if (m_lastCompilePdf.isEmpty() || !QFileInfo::exists(m_lastCompilePdf)) {
        QMessageBox::information(this, QStringLiteral("打印"),
                                 QStringLiteral("还没有可打印的 PDF，请先编译（Ctrl+Return）。"));
        return;
    }
    QPdfDocument document;
    if (document.load(m_lastCompilePdf) != QPdfDocument::Error::None
        || document.pageCount() <= 0) {
        QMessageBox::warning(this, QStringLiteral("打印失败"),
                             QStringLiteral("无法读取编译产物 PDF。"));
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(QFileInfo(m_lastCompilePdf).completeBaseName());
    QPrintDialog dialog(&printer, this);
    dialog.setWindowTitle(QStringLiteral("打印"));
    if (dialog.exec() != QDialog::Accepted) return;

    QPainter painter;
    if (!painter.begin(&printer)) {
        QMessageBox::warning(this, QStringLiteral("打印失败"),
                             QStringLiteral("无法启动打印作业。"));
        return;
    }
    const QRectF area = printer.pageRect(QPrinter::DevicePixel);
    for (int page = 0; page < document.pageCount(); ++page) {
        if (page > 0 && !printer.newPage()) break;
        const QSizeF pt = document.pagePointSize(page);
        if (pt.isEmpty()) continue;
        // 等比缩放到可打印区域并居中，避免拉伸变形。
        const double scale = qMin(area.width() / pt.width(), area.height() / pt.height());
        const QSize pixelSize(qMax(1, qRound(pt.width() * scale)),
                              qMax(1, qRound(pt.height() * scale)));
        const QImage image = document.render(page, pixelSize);
        if (image.isNull()) continue;
        const double x = area.x() + (area.width() - image.width()) / 2.0;
        const double y = area.y() + (area.height() - image.height()) / 2.0;
        painter.drawImage(QPointF(x, y), image);
    }
    painter.end();
    setStatus(QStringLiteral("已发送打印任务：%1 页").arg(document.pageCount()));
}

void MainWindow::onResetLayout() {
    const paper::AppConfig defaults = paper::AppConfig::defaults();
    m_config.latexShellSplitRatio = defaults.latexShellSplitRatio;
    m_config.latexEditorLogRatio = defaults.latexEditorLogRatio;
    m_config.latexTriPaneRatio = defaults.latexTriPaneRatio;
    m_config.wordShellNavRatio = defaults.wordShellNavRatio;
    m_config.sideDockWidth = defaults.sideDockWidth;
    m_config.latexTriPaneEnabled = defaults.latexTriPaneEnabled;
    m_userEditorSizes = {1, 1};

    if (m_latexShell) m_latexShell->restoreLayout(m_config);
    if (m_wordShell) m_wordShell->restoreLayout(m_config);
    if (m_sideDock) {
        m_sideDock->show();
        resizeDocks({m_sideDock}, {m_config.sideDockWidth}, Qt::Horizontal);
    }
    if (m_actTriPane) {
        const QSignalBlocker blocker(m_actTriPane);
        m_actTriPane->setChecked(m_config.latexTriPaneEnabled);
    }
    applyPdfPanePlacement();
    if (m_latexShell && m_latexShell->logPanel()) m_latexShell->logPanel()->show();
    captureLayoutToConfig();
    m_config.save();
    setStatus(QStringLiteral("布局已重置：大纲限宽、编辑器占满剩余宽度"));
}

void MainWindow::onFocusWriting() {
    if (m_sideDock) m_sideDock->hide();
    if (m_taskDock) m_taskDock->hide();
    if (m_actTaskWorkbench) {
        const QSignalBlocker blocker(m_actTaskWorkbench);
        m_actTaskWorkbench->setChecked(false);
    }
    if (m_latexShell && m_latexShell->logPanel()) m_latexShell->logPanel()->hide();
    syncSidePanelActions();
    if (m_lastMode == 1 && m_visualEditor) m_visualEditor->setFocus();
    else if (m_sourceEditor) m_sourceEditor->setFocus();
    setStatus(QStringLiteral("专注写作：侧栏与日志已隐藏（视图 → 重置布局 可恢复）"));
}

void MainWindow::saveWindowLayout() {
    QSettings settings(paper::apppaths::settingsFile(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/state"), saveState());
    settings.setValue(QStringLiteral("window/maximized"), isMaximized());
    settings.setValue(QStringLiteral("layout/mode"), m_lastMode);
    // 开始页会临时收起侧栏；此处要保存「进入开始页前」的可见性，
    // 否则在开始页关窗口会把「侧栏已隐藏」永久写进配置。
    const bool welcomeShown = m_welcomePage && centralWidget() == m_welcomePage;
    settings.setValue(QStringLiteral("layout/sideDockVisible"),
                      welcomeShown ? m_sideDockBeforeWelcome
                                   : (m_sideDock && m_sideDock->isVisible()));
    settings.setValue(QStringLiteral("layout/taskDockVisible"),
                      welcomeShown ? m_taskDockBeforeWelcome
                                   : (m_taskDock && m_taskDock->isVisible()));
    settings.setValue(QStringLiteral("layout/logVisible"),
                      m_latexShell && m_latexShell->logPanel()
                          && m_latexShell->logPanel()->isVisible());
    settings.sync();
}

void MainWindow::restoreWindowLayout() {
    QSettings settings(paper::apppaths::settingsFile(), QSettings::IniFormat);
    const QByteArray geometry = settings.value(QStringLiteral("window/geometry")).toByteArray();
    bool restored = false;
    if (!geometry.isEmpty()) restored = restoreGeometry(geometry);

    // 6.1.2（P1-7）：恢复出来的几何必须仍然可用，否则会被「坏状态锁死」——
    // 例如上次在最小化/异常状态下保存，之后每次启动都停在 160×28。
    bool onScreen = false;
    const QRect frame = frameGeometry();
    for (const QScreen* s : QGuiApplication::screens()) {
        if (s->availableGeometry().intersects(frame)) {
            onScreen = true;
            break;
        }
    }
    if (!restored || width() < minimumWidth() || height() < minimumHeight() || !onScreen) {
        resize(1440, 900);
        if (const QScreen* s = screen()) {
            const QRect avail = s->availableGeometry();
            move(avail.center() - QPoint(width() / 2, height() / 2));
        }
    }
    const QByteArray state = settings.value(QStringLiteral("window/state")).toByteArray();
    if (!state.isEmpty()) restoreState(state);
    if (m_sideDock) {
        const bool visible = settings.value(QStringLiteral("layout/sideDockVisible"), true).toBool();
        m_sideDock->setVisible(visible);
    }
    if (m_taskDock) {
        m_taskDock->setVisible(
            settings.value(QStringLiteral("layout/taskDockVisible"), false).toBool());
    }
    if (m_latexShell && m_latexShell->logPanel()) {
        m_latexShell->logPanel()->setVisible(
            settings.value(QStringLiteral("layout/logVisible"), true).toBool());
    }
    if (settings.value(QStringLiteral("window/maximized"), false).toBool()) {
        showMaximized();
    }
    syncSidePanelActions();
}

int MainWindow::viewMode() const { return m_lastMode; }

void MainWindow::openExternalFile(const QString& path) {
    // 6.1.2（P1-7）：只加载文档，不做任何 resize / restoreGeometry。
    // 窗口尺寸在构造期（含 geometry 校验）已经确定，show() 之前不会被文档加载影响。
    if (!QFileInfo::exists(path)) {
        setStatus(QStringLiteral("文件不存在：") + path);
        return;
    }
    openFileQuiet(path);
    raise();
    activateWindow();
}

void MainWindow::onOpenFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("打开 LaTeX 文件"), QString(),
        QStringLiteral("LaTeX (*.tex);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    openFileQuiet(path);
}

bool MainWindow::openFileQuiet(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStatus(QStringLiteral("无法打开文件：") + file.errorString());
        return false;
    }
    QTextStream in(&file);
    const QString content = in.readAll();
    file.close();

    hideWelcomePage();
    if (m_activeDocHost) showDocumentHost(nullptr);
    m_currentFile = path;
    m_libraryManager.setProjectFile(path);
    applyLibraryScope();
    activeModel()->replaceAll(content, QStringLiteral("open"));
    m_sourceEditor->setSourceSilently(activeModel()->source());
    m_visualEditor->setResourceDirectory(QFileInfo(path).absolutePath());
    m_visualEditor->renderProjection();
    m_dirty = false;
    updateTitle();

    // 同目录 references.bib 并入当前作用域的活动库（项目隔离后即项目库）。
    QString status = QStringLiteral("已打开 ") + QFileInfo(path).fileName();
    const QDir dir = QFileInfo(path).absoluteDir();
    for (const QString& name : {QStringLiteral("references.bib"),
                                QFileInfo(path).completeBaseName() + QStringLiteral(".bib")}) {
        const QString bibPath = dir.absoluteFilePath(name);
        if (!QFileInfo::exists(bibPath)) continue;
        QFile bib(bibPath);
        if (!bib.open(QIODevice::ReadOnly)) continue;
        const PaperStudio::Bib::ParseResult parsed =
            PaperStudio::Bib::parseBib(QString::fromUtf8(bib.readAll()));
        bib.close();
        int added = 0;
        for (const PaperStudio::Bib::BibEntry& e : parsed.entries) {
            if (m_library.add(e).action == QStringLiteral("added")) ++added;
        }
        m_library.save();
        appendStatus(&status, QStringLiteral("%1 并入 %2 条文献").arg(name).arg(added));
        break;
    }
    m_bibPanel->refreshLocal();
    m_sessions.addRecent(path);
    updateRecentMenu();
    saveSessionState();
    setStatus(status);
    onHealthCheck();
    refreshAllPanels();
    if (m_config.collaborationEnabled) applyCollaborationConfig();
    return true;
}

void MainWindow::onSaveFile() {
    QString path = m_currentFile;
    if (path.isEmpty()) {
        path = QFileDialog::getSaveFileName(
            this, QStringLiteral("保存 LaTeX 文件"), QString(),
            QStringLiteral("LaTeX (*.tex);;所有文件 (*.*)"));
        if (path.isEmpty()) return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("错误"),
                             QStringLiteral("无法保存文件：") + file.errorString());
        return;
    }
    paper::DocumentModel* model = activeModel();
    QTextStream out(&file);
    out << model->source();
    file.close();
    const bool wasUntitled = m_currentFile.isEmpty();
    m_currentFile = path;
    m_visualEditor->setResourceDirectory(QFileInfo(path).absolutePath());
    if (wasUntitled) {
        m_libraryManager.setProjectFile(path);
        applyLibraryScope();
    }
    model->markClean();
    if (m_activeDocHost && m_activeDocHost->session()) {
        QString error;
        if (!m_activeDocHost->session()->save(&error)) {
            QMessageBox::warning(this, QStringLiteral("错误"), error);
        } else {
            m_activeDocHost->session()->setDirty(false);
            if (m_workspace) {
                m_workspace->updateDirty(m_activeDocHost->session()->id(), false);
            }
        }
    }
    mirrorActiveToGlobal();
    m_dirty = false;
    updateTitle();
    m_sessions.clearSnapshot(path);
    m_sessions.addRecent(path);
    updateRecentMenu();
    saveSessionState();
    setStatus(QStringLiteral("已保存 ") + path);
}

void MainWindow::onUndo() {
    paper::DocumentModel* model = activeModel();
    if (model->undo()) {
        m_sourceEditor->setSourceSilently(model->source());
        activeController()->onSourceEdited(qMin(m_sourceEditor->textCursor().position(),
                                                model->source().size()));
        m_visualEditor->renderProjection();
        refreshOutlines();
        updateFormatToolbarState();
        checkHealthQuiet();
        onCursorNodeChanged(m_visualEditor->nodeIdAtViewPos(
            m_visualEditor->textCursor().position()));
        mirrorActiveToGlobal();
        markDirty();
        syncDirtyFromSource();
    }
}

void MainWindow::onRedo() {
    paper::DocumentModel* model = activeModel();
    if (model->redo()) {
        m_sourceEditor->setSourceSilently(model->source());
        activeController()->onSourceEdited(qMin(m_sourceEditor->textCursor().position(),
                                                model->source().size()));
        m_visualEditor->renderProjection();
        refreshOutlines();
        updateFormatToolbarState();
        checkHealthQuiet();
        onCursorNodeChanged(m_visualEditor->nodeIdAtViewPos(
            m_visualEditor->textCursor().position()));
        mirrorActiveToGlobal();
        markDirty();
        syncDirtyFromSource();
    }
}

void MainWindow::updateModeLabel() {
    paper::DocumentModel* model = activeModel();
    const bool sourceMode = activeController()->mode() == paper::EditMode::Source;
    const QString modeText = sourceMode ? QStringLiteral("代码模式")
                                        : QStringLiteral("排版模式");
    const int nodeCount = model->ast() ? model->ast()->children.size() : 0;
    setStatus(QStringLiteral("当前：%1　节点：%2　字符：%3")
                  .arg(modeText)
                  .arg(nodeCount)
                  .arg(model->source().size()));
    if (m_wordShell) {
        const paper::TextStats stats = paper::TextStatistics::count(model->source());
        m_wordShell->setWordCount(stats.words, stats.estimatedPages);
    }
}

void MainWindow::onCitationKeysRequested(const QStringList& keys) {
    if (keys.isEmpty()) return;
    if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();

    int offset = (activeController()->mode() == paper::EditMode::Source)
                     ? m_sourceEditor->textCursor().position()
                     : m_visualEditor->viewCursorToSource();
    offset = qBound(0, offset, activeModel()->source().size());

    bool movedFromPreamble = false;
    const QPair<QString, int> result = PaperStudio::Bib::CitationService::insertCitation(
        activeModel()->source(), offset, keys, QStringLiteral("cite"), &movedFromPreamble);
    activeModel()->replaceAll(result.first, QStringLiteral("insert-citation"));
    markDirty();
    m_sourceEditor->setSourceSilently(result.first);
    QTextCursor cursor = m_sourceEditor->textCursor();
    cursor.setPosition(qBound(0, result.second, result.first.size()));
    m_sourceEditor->setTextCursor(cursor);
    m_visualEditor->renderProjection();

    onHealthCheck();
    refreshAllPanels();
    if (movedFromPreamble) {
        setStatus(QStringLiteral("光标原在导言区，引用已自动插入到正文开头（\\begin{document} 后）"));
    }
}

bool MainWindow::checkHealthQuiet() {
    const PaperStudio::Bib::HealthReport report =
        PaperStudio::Bib::CitationService::checkHealth(activeModel()->source(), m_library);

    QSet<int> lines;
    QStringList details;
    for (auto it = report.missing.constBegin(); it != report.missing.constEnd(); ++it) {
        for (int line : it.value()) {
            lines.insert(line);
            details << QStringLiteral("%1（第 %2 行）").arg(it.key()).arg(line);
        }
    }
    for (const QString& empty : report.emptyCitations) {
        details << QStringLiteral("空引用 %1（请在代码模式删除）").arg(empty);
    }
    m_citeErrorLines = lines;
    m_lastMissingDetails = details;
    m_lastMissingMap = report.missing;
    updateErrorMarks();

    if (details.isEmpty()) {
        setStatus(QStringLiteral("引用健康：%1 处引用 / %2 条文献 · 未引用 %3 条")
                      .arg(report.occurrences.size())
                      .arg(m_library.all().size())
                      .arg(report.unreferenced.size()));
        if (m_bibPanel) m_bibPanel->setHealthHint(QString());
        return false;
    }

    const QString summary = QStringLiteral("断链 %1 处：%2")
                                .arg(details.size())
                                .arg(details.mid(0, 3).join(QStringLiteral("、")));
    setStatus(summary);
    if (m_bibPanel) {
        m_bibPanel->setHealthHint(
            QStringLiteral("引用断链（非阻塞）：%1。可在源码中红色行查看，或点「检查断链」查看全部。")
                .arg(details.mid(0, 6).join(QStringLiteral("、"))));
    }
    return true;
}

void MainWindow::onHealthCheck() {
    checkHealthQuiet();
}

void MainWindow::onCheckLinksExplicit() {
    const bool missing = checkHealthQuiet();
    if (!missing) {
        setStatus(QStringLiteral("引用健康：全部 citation key 均已在本地库找到"));
        return;
    }
    QMessageBox::warning(this, QStringLiteral("引用断链"),
                         QStringLiteral("以下 citation key 未在本地库找到：\n")
                             + m_lastMissingDetails.mid(0, 12).join(QStringLiteral("\n")));
}

void MainWindow::updateErrorMarks() {
    QSet<int> all = m_compileErrorLines;
    all.unite(m_citeErrorLines);
    m_sourceEditor->setErrorLines(all);
}

void MainWindow::onCitationHover(int offset, QPoint globalPos) {
    bool found = false;
    const PaperStudio::Bib::CiteOccurrence occ =
        PaperStudio::Bib::CitationService::citationAt(activeModel()->source(), offset, &found);
    if (!found || occ.keys.isEmpty()) {
        QToolTip::hideText();
        return;
    }
    QToolTip::showText(globalPos + QPoint(14, 18),
                       paper::citationCardHtml(occ.keys, m_library),
                       this, QRect(), 15000);
}

void MainWindow::onCitationHoverEnd() {
    QToolTip::hideText();
}

void MainWindow::onFixCitations() {
    const PaperStudio::Bib::HealthReport report =
        PaperStudio::Bib::CitationService::checkHealth(activeModel()->source(), m_library);
    if (report.missing.isEmpty() && report.emptyCitations.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("引用健康"),
                                 QStringLiteral("当前文档没有断链引用。"));
        return;
    }
    if (report.missing.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("引用健康"),
            QStringLiteral("未发现断链 key，但存在 %1 条空引用：\n%2\n\n请在代码模式删除这些命令。")
                .arg(report.emptyCitations.size())
                .arg(report.emptyCitations.mid(0, 12).join(QStringLiteral("\n"))));
        return;
    }

    paper::CitationFixDialog dialog(report, &m_library, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QList<paper::CitationFixDialog::Fix> fixes = dialog.fixes();
    if (fixes.isEmpty()) return;

    const QString updated = paper::applyCitationFixes(activeModel()->source(), fixes);
    if (updated == activeModel()->source()) return;
    activeModel()->replaceAll(updated, QStringLiteral("fix-citations"));
    markDirty();
    m_sourceEditor->setSourceSilently(updated);
    m_visualEditor->renderProjection();
    onHealthCheck();
    refreshAllPanels();
    setStatus(QStringLiteral("已应用 %1 项修复（可撤销）").arg(fixes.size()));
}

void MainWindow::onRefreshCitationFormat(const QString& styleId) {
    const QString before = activeModel()->source();
    const QHash<QString, QString> labels =
        PaperStudio::Bib::CitationService::citationLabels(before, m_library, styleId);
    const QString command =
        PaperStudio::Bib::CitationService::citationCommandForStyle(styleId);

    // 先把全文 cite 命令统一为当前样式对应的 natbib 命令，
    // 让 PDF 编译结果也与可视化中的 [1] / (作者, 年份) 一致。
    QString after = before;
    const QList<PaperStudio::Bib::CiteOccurrence> cites =
        PaperStudio::Bib::CitationService::scanCitations(before);
    for (int i = cites.size() - 1; i >= 0; --i) {
        const auto& occ = cites.at(i);
        const QString replacement = QStringLiteral("\\") + command + QLatin1Char('{')
            + occ.keys.join(QLatin1Char(',')) + QLatin1Char('}');
        after.replace(occ.start, occ.end - occ.start, replacement);
    }

    const bool authorDate = command == QStringLiteral("citep");
    const QString fromOpt = authorDate ? QStringLiteral("numbers") : QStringLiteral("authoryear");
    const QString toOpt = authorDate ? QStringLiteral("authoryear") : QStringLiteral("numbers");
    after.replace(QStringLiteral("\\usepackage[") + fromOpt + QStringLiteral("]{gbt7714}"),
                  QStringLiteral("\\usepackage[") + toOpt + QStringLiteral("]{gbt7714}"));
    const QString fromBst = authorDate ? QStringLiteral("gbt7714-numerical")
                                       : QStringLiteral("gbt7714-author-date");
    const QString toBst = authorDate ? QStringLiteral("gbt7714-author-date")
                                     : QStringLiteral("gbt7714-numerical");
    after.replace(QStringLiteral("\\bibliographystyle{") + fromBst + QLatin1Char('}'),
                  QStringLiteral("\\bibliographystyle{") + toBst + QLatin1Char('}'));

    m_visualEditor->setCitationLabels(labels);
    if (after != before) {
        activeModel()->replaceAll(after, QStringLiteral("refresh-citation-format"));
        markDirty();
        m_sourceEditor->setSourceSilently(after);
    }
    m_visualEditor->renderProjection();
    onHealthCheck();
    refreshAllPanels();
    setStatus(QStringLiteral("已更新引用格式：%1（%2 处引用）")
                  .arg(PaperStudio::Bib::CitationFormatter::styleName(styleId))
                  .arg(cites.size()));
}

void MainWindow::onImportCenter() {
    paper::ImportCenterDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    const auto result = PaperStudio::Bib::ImportFilterRegistry::instance()
                            .import(dialog.filePath(), dialog.filterId());
    int added = 0;
    for (const PaperStudio::Bib::BibEntry& entry : result.entries) {
        if (m_library.add(entry).action == QStringLiteral("added")) ++added;
    }
    m_library.save();
    m_bibPanel->refreshLocal();
    onHealthCheck();
    setStatus(QStringLiteral("题录导入完成：新增 %1 条").arg(added));
}

void MainWindow::onExportCenter() {
    const QList<PaperStudio::Bib::BibEntry> entries = m_library.all();
    paper::ExportCenterDialog dialog(entries, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString text = PaperStudio::Bib::ReferenceExporter::exportText(entries, dialog.format());
    QFile file(dialog.filePath());
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, QStringLiteral("导出失败"), file.errorString());
        return;
    }
    file.write(text.toUtf8());
    file.close();
    setStatus(QStringLiteral("已导出 %1 条题录").arg(entries.size()));
}

void MainWindow::onFindDuplicates() {
    paper::DuplicateDialog dialog(m_library.all(), this);
    if (dialog.exec() != QDialog::Accepted) return;
    int handled = 0;
    for (const paper::DuplicateResolution& resolution : dialog.resolutions()) {
        if (resolution.action == paper::DuplicateResolution::TrashSecond) {
            if (m_library.remove(resolution.duplicateKey, true)) ++handled;
        } else if (resolution.action == paper::DuplicateResolution::Merge) {
            PaperStudio::Bib::BibEntry* preferred = m_library.get(resolution.preferredKey);
            const PaperStudio::Bib::BibEntry* duplicate = m_library.get(resolution.duplicateKey);
            if (preferred && duplicate) {
                PaperStudio::Bib::BibEntry merged = *preferred;
                if (merged.notes.isEmpty()) merged.notes = duplicate->notes;
                m_library.update(resolution.preferredKey, merged);
                m_library.remove(resolution.duplicateKey, true);
                ++handled;
            }
        }
    }
    m_library.save();
    m_bibPanel->refreshLocal();
    setStatus(QStringLiteral("查重处理完成：%1 对").arg(handled));
}

void MainWindow::onStyleManager() {
    paper::StyleManagerDialog dialog(this, m_config.stylesDir);
    dialog.exec();
}

void MainWindow::onFullTextRequested() {
    const QStringList keys = m_bibPanel ? m_bibPanel->selectedKeys() : QStringList{};
    if (keys.isEmpty()) {
        setStatus(QStringLiteral("请先选择一条文献，再查找开放全文"));
        return;
    }
    const PaperStudio::Bib::BibEntry* entry = m_library.get(keys.first());
    if (!entry) return;
    PaperStudio::Bib::FullTextLocator locator(paper::AppConfig::defaultCachePath(),
                                   m_config.cacheTtlHours * 3600);
    const QList<PaperStudio::Bib::FullTextCandidate> candidates =
        locator.find(*entry, m_config.enabledSources);
    if (candidates.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("查找开放全文"),
                                 QStringLiteral("未找到开放源 PDF 链接。请手动关联本地 PDF。"));
        return;
    }
    QMenu menu(this);
    for (const PaperStudio::Bib::FullTextCandidate& candidate : candidates) {
        QAction* action = menu.addAction(candidate.source + QStringLiteral(" — ")
                                         + candidate.url);
        action->setData(candidate.url);
        action->setToolTip(candidate.licenseNote);
    }
    QAction* chosen = menu.exec(QCursor::pos());
    if (!chosen) return;
    QDesktopServices::openUrl(QUrl(chosen->data().toString()));
    setStatus(QStringLiteral("已在浏览器中打开开放源 PDF 链接；请手动关联本地文件"));
}

void MainWindow::onImportPdfFolder() {
    const QString dir = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择包含 PDF 的文件夹"));
    if (dir.isEmpty()) return;
    const PaperStudio::Bib::PdfImportOutcome outcome =
        PaperStudio::Bib::importPdfFolder(dir, true);
    int added = 0;
    for (const PaperStudio::Bib::BibEntry& entry : outcome.entries) {
        if (m_library.add(entry).action == QStringLiteral("added")) ++added;
    }
    m_library.save();
    m_bibPanel->refreshLocal();
    setStatus(QStringLiteral("PDF 导入完成：新增 %1 条，待补全 %2 条")
                  .arg(added).arg(outcome.unresolved.size()));
}

void MainWindow::onSymbolPanel() {
    activateSideTab(m_symbolPanelHost);
}

void MainWindow::onCommandWizard() {
    paper::CommandWizardDialog dialog(this);
    // 注入当前文档目录（图片相对路径基准）与文献库快照（引用页）
    if (!m_currentFile.isEmpty())
        dialog.setBaseDirectory(QFileInfo(m_currentFile).absoluteDir().absolutePath());
    QVector<paper::WizardCiteItem> citeItems;
    const auto entries = m_library.all();
    for (const auto& entry : entries) {
        paper::WizardCiteItem item;
        item.key = entry.key;
        const QString title = entry.title();
        item.title = title.size() > 28 ? title.left(28) + QStringLiteral("…") : title;
        item.year = entry.year();
        citeItems.append(item);
    }
    dialog.setCiteEntries(citeItems);
    if (dialog.exec() != QDialog::Accepted) return;
    if (m_primarySourceEditor) {
        m_primarySourceEditor->insertPlainText(dialog.generatedLatex());
        m_primarySourceEditor->setFocus();
        setStatus(QStringLiteral("已插入向导生成的 LaTeX 片段"));
    }
}

void MainWindow::onKeymap() {
    paper::KeymapDialog dialog(this);
    dialog.exec();
}

void MainWindow::activateSideTab(QWidget* widget) {
    if (!widget || !m_sideTabs) return;
    const int index = m_sideTabs->indexOf(widget);
    if (index < 0) return;
    m_sideDock->show();
    m_sideDock->raise();
    m_sideTabs->setCurrentIndex(index);
}

void MainWindow::onSettings() { openSettings(0); }

void MainWindow::onEngineSettings() { openSettings(2); }

void MainWindow::openSettings(int tab) {
    captureLayoutToConfig();
    paper::SettingsDialog dialog(m_config, this);
    if (tab > 0) dialog.setCurrentTab(tab);
    if (dialog.exec() != QDialog::Accepted) return;
    m_config = dialog.config();
    m_config.save();
    applyConfig();
    setStatus(QStringLiteral("设置已保存"));
}

void MainWindow::onStopCompile() {
    if (!m_compileWatcher) {
        setStatus(QStringLiteral("当前没有正在进行的编译"));
        return;
    }
    if (m_compileCancel) m_compileCancel->store(true);
    if (m_compileProgress && m_compileProgress->isVisible()) {
        m_compileProgress->setLabelText(QStringLiteral("正在停止编译…"));
        m_compileProgress->setCancelButton(nullptr);
    }
    setStatus(QStringLiteral("正在停止编译…"));
}

void MainWindow::onShowCompileLog() {
    if (!m_latexShell || !m_latexShell->logPanel()) return;
    auto* panel = m_latexShell->logPanel();
    panel->show();
    panel->showLogTab();
    setStatus(QStringLiteral("已显示编译日志"));
}

void MainWindow::onCleanBuildDir() {
    const QString dir = buildWorkDir();
    if (!QDir(dir).exists()) {
        setStatus(QStringLiteral("构建目录不存在，无需清理"));
        return;
    }
    if (m_compileWatcher) {
        QMessageBox::information(this, QStringLiteral("清理构建目录"),
                                 QStringLiteral("请先停止正在进行的编译。"));
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("清理构建目录"),
        QStringLiteral("将删除：\n%1\n\n中间产物与已生成的 PDF 会被移除，源码文件不受影响。\n"
                       "下次编译会重新生成（首次仍可能需要下载宏包）。\n\n确定继续？")
            .arg(QDir::toNativeSeparators(dir)));
    if (answer != QMessageBox::Yes) return;

    QDir target(dir);
    const bool ok = target.removeRecursively();
    if (ok) {
        m_lastCompilePdf.clear();
        m_compileErrorLines.clear();
        updateErrorMarks();
        if (m_latexShell && m_latexShell->logPanel()) m_latexShell->logPanel()->clear();
        setStatus(QStringLiteral("构建目录已清理"));
    } else {
        setStatus(QStringLiteral("部分文件被占用，未能完全清理构建目录"));
    }
}

void MainWindow::onCheckUpdate() {
    if (m_updateWatcher) {
        setStatus(QStringLiteral("更新检查已在进行中"));
        return;
    }
    if (m_config.updateManifestUrl.trimmed().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("检查更新"),
                                 QStringLiteral("请先在「设置 → 更新」中填写更新清单 URL。"));
        return;
    }

    auto* watcher = new QFutureWatcher<QPair<paper::update::UpdateInfo, QString>>(this);
    m_updateWatcher = watcher;
    connect(watcher, &QFutureWatcher<QPair<paper::update::UpdateInfo, QString>>::finished,
            this, &MainWindow::onUpdateChecked);
    {
        QSettings settings;
        settings.setValue(QStringLiteral("update/lastCheckMs"),
                          QDateTime::currentMSecsSinceEpoch());
    }
    const QString url = m_config.updateManifestUrl.trimmed();
    watcher->setFuture(QtConcurrent::run([url]() {
        paper::update::UpdateChecker checker;
        QString error;
        const paper::update::UpdateInfo info = checker.check(url, &error);
        return qMakePair(info, error);
    }));
    setStatus(QStringLiteral("正在检查更新…"));
}

void MainWindow::onUpdateChecked() {
    auto* watcher = static_cast<QFutureWatcher<QPair<paper::update::UpdateInfo, QString>>*>(sender());
    if (!watcher) return;
    const QPair<paper::update::UpdateInfo, QString> result = watcher->result();
    watcher->deleteLater();
    if (m_updateWatcher == watcher) m_updateWatcher = nullptr;

    if (!result.first.isValid()) {
        const QString message = result.second.isEmpty()
                                    ? QStringLiteral("更新清单无效") : result.second;
        setStatus(QStringLiteral("检查更新失败：%1").arg(message));
        return;
    }
    const paper::update::UpdateInfo& info = result.first;
    if (!paper::update::UpdateChecker::isNewer(
            info.version, QCoreApplication::applicationVersion())) {
        setStatus(QStringLiteral("已是最新版本 %1")
                      .arg(QCoreApplication::applicationVersion()));
        return;
    }

    const QString detail = info.notes.isEmpty()
                               ? info.version : QStringLiteral("%1\n\n%2").arg(info.version, info.notes);
    const auto answer = QMessageBox::question(
        this, QStringLiteral("发现新版本"),
        QStringLiteral("当前版本：%1\n可用版本：%2\n\n%3\n\n是否下载？")
            .arg(QCoreApplication::applicationVersion(), info.version, detail),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer != QMessageBox::Yes || info.downloadUrl.isEmpty()) return;

    if (m_downloadWatcher) {
        setStatus(QStringLiteral("更新下载已在进行中"));
        return;
    }
    auto* downloadWatcher = new QFutureWatcher<paper::update::DownloadResult>(this);
    m_downloadWatcher = downloadWatcher;
    connect(downloadWatcher, &QFutureWatcher<paper::update::DownloadResult>::finished,
            this, &MainWindow::onUpdateDownloaded);
    const QString url = info.downloadUrl;
    const QString sha = info.sha256;
    const qint64 size = info.size;
    downloadWatcher->setFuture(QtConcurrent::run([url, sha, size]() {
        paper::update::UpdateChecker checker;
        return checker.download(url, sha, QString(), size);
    }));
    setStatus(QStringLiteral("正在下载更新 %1…").arg(info.version));
}

void MainWindow::onUpdateDownloaded() {
    auto* watcher = static_cast<QFutureWatcher<paper::update::DownloadResult>*>(sender());
    if (!watcher) return;
    const paper::update::DownloadResult result = watcher->result();
    watcher->deleteLater();
    if (m_downloadWatcher == watcher) m_downloadWatcher = nullptr;
    if (!result.ok) {
        setStatus(QStringLiteral("下载更新失败：%1").arg(result.error));
        QMessageBox::warning(this, QStringLiteral("下载失败"), result.error);
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("更新已下载"),
        QStringLiteral("校验通过：\n%1\n\n现在打开安装程序？（下载的是便携包时仅打开所在目录）")
            .arg(result.filePath),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer != QMessageBox::Yes) return;
    QString error;
    if (!paper::update::UpdateChecker::install(result.filePath, &error)) {
        QMessageBox::warning(this, QStringLiteral("无法启动更新"), error);
    }
}

void MainWindow::onCompile() {
    if (m_compileWatcher) {
        setStatus(QStringLiteral("编译进行中…"));
        return;
    }
    if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();

    // 6.1.4（报告 P0-3 第 5 条）：编译前先确认引擎存在。
    // 引擎缺失时以前会走完整准备流程、最后抛一个「0 错误 0 警告」的失败框；
    // 现在直接把用户带到自检窗口，让「引擎未就绪」发生在点击之前。
    const QString engineProfile = m_config.engineProfile.isEmpty()
                                      ? QStringLiteral("tectonic") : m_config.engineProfile;
    const QString engineExecutable = resolveEngineExecutable();
    {
        if (engineExecutable.isEmpty()) {
            setStatus(QStringLiteral("编译引擎未就绪，已打开引擎自检"));
            openEngineCheck();
            return;
        }
    }

    const QString sourceDir = m_currentFile.isEmpty()
        ? QString()
        : QFileInfo(m_currentFile).absoluteDir().absolutePath();
    const paper::CompileSessionResult session = paper::prepareCompile(
        activeModel()->source(),
        PaperStudio::Bib::writeBib(m_library.all()),
        buildWorkDir(), QString(), QString(), sourceDir);
    if (!session.ok) {
        QMessageBox::warning(this, QStringLiteral("编译准备失败"), session.error);
        return;
    }
    m_lineOffset = session.lineOffset;
    m_actCompile->setEnabled(false);
    QString prepNotes;
    if (!session.normalizedSymbols.isEmpty()) {
        prepNotes += QStringLiteral("；已自动转换 %1 处特殊符号").arg(session.normalizedSymbols.size());
    }
    if (!session.bibliographyFixes.isEmpty()) {
        prepNotes += QStringLiteral("；") + session.bibliographyFixes.join(QStringLiteral("；"));
    }
    const QString engineProfileName =
        paper::EngineProfileResolver::resolve(engineProfile).name;
    setStatus(QStringLiteral("正在编译（%1）…%2").arg(engineProfileName, prepNotes));

    auto* watcher = new QFutureWatcher<paper::CompileResult>(this);
    m_compileWatcher = watcher;
    connect(watcher, &QFutureWatcher<paper::CompileResult>::finished,
            this, &MainWindow::onCompileFinished);
    const int timeoutMs = m_compileTimeoutMs;

    // 首次编译可能要下载数 GB 宏包：给出阶段进度与取消按钮。
    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    m_compileCancel = cancelFlag;
    if (!m_compileProgress) {
        m_compileProgress = new QProgressDialog(this);
        m_compileProgress->setObjectName(QStringLiteral("compileProgress"));
        m_compileProgress->setWindowTitle(QStringLiteral("编译 PDF"));
        m_compileProgress->setWindowModality(Qt::WindowModal);
        m_compileProgress->setRange(0, 100);
        m_compileProgress->setMinimumDuration(0);
        m_compileProgress->setAutoClose(false);
        m_compileProgress->setAutoReset(false);
        m_compileProgress->setCancelButtonText(QStringLiteral("取消编译"));
        connect(m_compileProgress, &QProgressDialog::canceled, this, [this, cancelFlag]() {
            if (cancelFlag) cancelFlag->store(true);
            if (m_compileProgress) {
                m_compileProgress->setLabelText(
                    QStringLiteral("正在取消编译…（引擎会在当前步骤结束后退出）"));
                m_compileProgress->setCancelButton(nullptr);
            }
            setStatus(QStringLiteral("正在取消编译…"));
        });
    }
    m_compileProgress->setLabelText(QStringLiteral("准备工程…"));
    m_compileProgress->setValue(3);
    m_compileProgress->show();

    const paper::CompileOptions options{m_config.bundleCacheDir, m_config.bundleMirrorUrl,
                                        m_config.bundleOffline};
    watcher->setFuture(QtConcurrent::run([engineProfile, engineExecutable, session, timeoutMs,
                                          options, cancelFlag, this]() {
        paper::CompileService service;
        service.setEngineProfile(engineProfile, engineExecutable);
        service.setOptions(options);
        service.setCancelFlag(cancelFlag);
        // 回调用 QueuedConnection 投递到 GUI 线程；对象销毁时 Qt 会自动丢弃未投递事件。
        service.setProgressCallback([this](const paper::CompileProgress& p) {
            const paper::CompileProgress copy = p;
            QMetaObject::invokeMethod(
                this, [this, copy]() { updateCompileProgress(copy); }, Qt::QueuedConnection);
        });
        return service.compile(session.texPath, session.outDir, true, timeoutMs);
    }));
}

void MainWindow::updateCompileProgress(const paper::CompileProgress& progress) {
    if (!m_compileProgress || !m_compileProgress->isVisible()) return;
    QString text = progress.stage;
    if (progress.stage == QStringLiteral("下载宏包")) {
        text += QStringLiteral("…首次编译需要联网下载宏包，可能需要几分钟");
    } else if (progress.stage == QStringLiteral("生成格式")) {
        text += QStringLiteral("…正在生成本地格式文件");
    } else if (progress.stage == QStringLiteral("编译")) {
        text += QStringLiteral("…");
    }
    if (!progress.detail.isEmpty() && progress.stage != QStringLiteral("准备工程")) {
        text += QStringLiteral("\n") + progress.detail.left(120);
    }
    m_compileProgress->setLabelText(text);
    if (progress.percent >= 0) m_compileProgress->setValue(progress.percent);
    setStatus(QStringLiteral("编译中：") + progress.stage);
}

void MainWindow::onCompileFinished() {
    auto* watcher = static_cast<QFutureWatcher<paper::CompileResult>*>(sender());
    if (!watcher) return;
    const paper::CompileResult result = watcher->result();
    watcher->deleteLater();
    if (m_compileWatcher == watcher) m_compileWatcher = nullptr;
    m_actCompile->setEnabled(true);
    m_compileCancel.reset();
    if (m_compileProgress) {
        m_compileProgress->reset();
        m_compileProgress->hide();
        m_compileProgress->setCancelButtonText(QStringLiteral("取消编译"));
    }

    if (result.cancelled) {
        setStatus(QStringLiteral("编译已取消"));
        if (m_latexShell) m_latexShell->logPanel()->setResult(result, m_lineOffset);
        m_lastCompileLog = result.log;
        return;
    }
    if (result.timedOut) {
        setStatus(QStringLiteral("编译超时：可在 文件 → 设置 → 编译与引擎 调大「编译超时」"));
        if (m_latexShell) m_latexShell->logPanel()->setResult(result, m_lineOffset);
        m_lastCompileLog = result.log;
        QMessageBox::warning(
            this, QStringLiteral("编译超时"),
            QStringLiteral("引擎超过 %1 秒仍未结束，已终止。\n\n"
                           "常见原因：首次下载宏包过慢（约 2.8 GB），或文档陷入死循环。\n"
                           "可在「设置 → 编译与引擎」调大超时，或填写国内镜像 / 宏包缓存目录。")
                .arg(m_compileTimeoutMs / 1000));
        return;
    }

    QSet<int> lines;
    QStringList messages;
    for (const paper::CompileError& error : result.errors) {
        if (error.kind != QStringLiteral("error") || error.line < 1) continue;
        const int userLine = error.line - m_lineOffset;
        if (userLine >= 1) {
            lines.insert(userLine);
            messages << QStringLiteral("第 %1 行：%2").arg(userLine).arg(error.message);
        }
    }
    m_compileErrorLines = lines;
    updateErrorMarks();
    refreshAllPanels();
    if (m_latexShell) m_latexShell->logPanel()->setResult(result, m_lineOffset);
    m_lastCompilePdf = result.pdfPath;
    m_lastCompileLog = result.log;

    if (result.ok && !result.pdfPath.isEmpty()) {
        m_pdfPreview->loadPdf(result.pdfPath);
        // 显示侧栏后布局会重算，显式回到首页顶端，避免预览从第二页开始。
        m_pdfPreview->resetToStart();
        m_sideDock->show();
        m_sideTabs->setCurrentIndex(1);
        if (!result.synctexPath.isEmpty() && m_synctex.parseFile(result.synctexPath)) {
            m_pdfPreview->setSyncTex(&m_synctex);
        }
        setStatus(QStringLiteral("编译成功 · %1 ms · SyncTeX %2 点 · %3")
                      .arg(result.durationMs)
                      .arg(m_synctex.pointCount())
                      .arg(QFileInfo(result.pdfPath).fileName()));
        return;
    }

    const QString detail = messages.mid(0, 8).join(QStringLiteral("\n"));

    // 6.1.2：完整 stderr 落盘 + 同步到日志页，弹窗可复制。
    // 此前失败详情只在模态框里出现一次，关掉即丢，用户「能复现但无法描述」。
    QString logPath;
    if (!result.log.isEmpty()) {
        const QString logDir = QDir(paper::apppaths::configDir())
                                   .absoluteFilePath(QStringLiteral("logs"));
        QDir().mkpath(logDir);
        logPath = QDir(logDir).absoluteFilePath(QStringLiteral("last-compile.log"));
        QFile logFile(logPath);
        if (logFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
            QTextStream out(&logFile);
            out << result.log;
            logFile.close();
        }
    }
    if (m_latexShell && m_latexShell->logPanel()) {
        m_latexShell->logPanel()->setLogFile(logPath);
        m_latexShell->logPanel()->showLogTab();
    }

    if (messages.isEmpty()) {
        setStatus(QStringLiteral("编译失败：引擎未能完成编译（非文档错误），完整输出见「日志」页"));
    } else {
        setStatus(QStringLiteral("编译失败：") + detail.left(120));
    }

    QMessageBox box(this);
    box.setIcon(QMessageBox::Critical);
    box.setWindowTitle(QStringLiteral("编译失败"));
    box.setText(messages.isEmpty()
                    ? QStringLiteral("引擎未能完成编译。\n\n"
                                     "完整输出已写入「日志」页，并保存为 last-compile.log，"
                                     "可用下方「复制日志」贴给开发者。")
                    : detail);
    box.setDetailedText(result.log);
    QPushButton* copyLog = box.addButton(QStringLiteral("复制日志"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Ok);
    box.exec();
    if (box.clickedButton() == copyLog) {
        QApplication::clipboard()->setText(result.log);
    }
}

void MainWindow::onVisualEditRequested(const QString& nodeId, QPoint globalPos) {
    Q_UNUSED(globalPos);
    if (m_syncing) return;
    if (m_sourceEditor->toPlainText() != activeModel()->source()) syncFromSource();

    const paper::AstNode* node = activeModel()->sourceMap().nodeById(nodeId);
    if (!node) {
        setStatus(QStringLiteral("节点已变化，请重新选择"));
        return;
    }
    auto commitStructuredEdit = [this](int pos, int removed,
                                       const QString& inserted, const QString& label) {
        activeModel()->applyEdit(pos, removed, inserted, label);
        activeController()->onSourceEdited(pos + inserted.size());
        mirrorActiveToGlobal();
        markDirty();
        m_sourceEditor->setSourceSilently(activeModel()->source());
        m_visualEditor->renderProjection();
        onHealthCheck();
        refreshAllPanels();
    };

    if (node->type == paper::NodeType::Table) {
        paper::TableGrid grid =
            paper::TableAst::parse(activeModel()->source(), node->start, node->end);
        if (grid.rows <= 0 || grid.cols <= 0) {
            setStatus(QStringLiteral("表格结构无法解析，请在源码中编辑"));
            return;
        }
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("结构化表格编辑"));
        auto* layout = new QVBoxLayout(&dialog);
        auto* canvas = new paper::TableCanvasWidget(&dialog);
        canvas->setGrid(grid);
        auto* buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        layout->addWidget(canvas, 1);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (grid.hasUnsupported) {
            setStatus(QStringLiteral("表格含嵌套/复杂宏，未识别部分将按原文保留"));
        }
        if (dialog.exec() != QDialog::Accepted) return;
        const QString latex = paper::TableAst::toLatex(canvas->getGrid());
        const int removed = node->end - node->start;
        if (latex == activeModel()->source().mid(node->start, removed)) return;
        commitStructuredEdit(node->start, removed, latex,
                             QStringLiteral("table-structure-edit"));
        setStatus(QStringLiteral("已更新表格结构（单步可撤销）"));
        return;
    }

    if (node->type == paper::NodeType::MathInline ||
        node->type == paper::NodeType::MathDisplay) {
        const paper::NodeCapability mathCap =
            paper::NodeEditor::capability(node, activeModel()->source());
        if (!mathCap.textEditable) {
            setStatus(QStringLiteral("公式内容为空或不可编辑：") + mathCap.reason);
            return;
        }
        const QString oldLatex = activeModel()->source().mid(
            mathCap.textStart, mathCap.textEnd - mathCap.textStart);
        const QString newLatex = paper::FormulaEditorDialog::edit(oldLatex, this);
        if (newLatex.isEmpty() || newLatex == oldLatex) return;
        commitStructuredEdit(mathCap.textStart,
                             mathCap.textEnd - mathCap.textStart,
                             newLatex, QStringLiteral("formula-structure-edit"));
        setStatus(QStringLiteral("已更新公式（单步可撤销）"));
        return;
    }

    const paper::NodeCapability cap =
        paper::NodeEditor::capability(node, activeModel()->source());
    if (!cap.textEditable && !cap.propertiesEditable && !cap.rawEditable) {
        setStatus(QStringLiteral("该节点不可可视化编辑：") + cap.reason);
        return;
    }

    NodeEditDialog dialog(node, cap, activeModel()->source(), this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QVector<paper::NodeEdit> edits = dialog.edits();
    if (edits.isEmpty()) return;

    int cursor = -1;
    const QString updated = paper::NodeEditor::applyEdits(activeModel()->source(), edits, &cursor);
    if (updated == activeModel()->source()) return;

    activeModel()->replaceAll(updated, QStringLiteral("visual-node-edit"));
    activeController()->onSourceEdited(qBound(0, cursor, updated.size()));
    mirrorActiveToGlobal();
    markDirty();
    m_sourceEditor->setSourceSilently(updated);
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(qBound(0, cursor, updated.size()));
    m_sourceEditor->setTextCursor(c);
    m_visualEditor->renderProjection();

    const paper::AstNode* n = activeModel()->sourceMap().nodeAtSource(qMax(0, cursor - 1));
    m_visualEditor->highlightNode(n ? n->id : QString());
    onHealthCheck();
    setStatus(QStringLiteral("已更新节点（%1 项源码变更，可撤销）").arg(edits.size()));
}

void MainWindow::onVisualInsertRequested(const QString& nodeId, QPoint globalPos) {
    Q_UNUSED(globalPos);
    if (m_syncing) return;
    const paper::AstNode* node = activeModel()->sourceMap().nodeById(nodeId);
    if (!node) {
        setStatus(QStringLiteral("节点已变化，请重新选择"));
        return;
    }

    const QStringList kinds = {
        QStringLiteral("新章节 \\section"),
        QStringLiteral("新小节 \\subsection"),
        QStringLiteral("强调文本 \\textbf"),
        QStringLiteral("普通段落")
    };
    bool ok = false;
    const QString kind = QInputDialog::getItem(
        this, QStringLiteral("插入节点"), QStringLiteral("在选中节点后插入："),
        kinds, 0, false, &ok);
    if (!ok || kind.isEmpty()) return;
    const QString text = QInputDialog::getText(
        this, QStringLiteral("插入节点"), QStringLiteral("内容："),
        QLineEdit::Normal, QStringLiteral("新内容"), &ok);
    if (!ok || text.isEmpty()) return;

    QString snippet;
    if (kind == kinds.at(0) || kind == kinds.at(1)) {
        const QString cmd = kind == kinds.at(0)
                                ? QStringLiteral("section") : QStringLiteral("subsection");
        snippet = QStringLiteral("\\%1{%2}").arg(cmd, text);
    } else if (kind == kinds.at(2)) {
        snippet = QStringLiteral("\\textbf{%1}").arg(text);
    } else {
        snippet = text;
    }

    // 避免与插入点两侧已有换行重复：插入点后已有换行则只补前置换行。
    const QString& src = activeModel()->source();
    const bool nextNewline = node->end < src.size() && src.at(node->end) == QLatin1Char('\n');
    const bool prevNewline = node->end > 0 && src.at(node->end - 1) == QLatin1Char('\n');
    if (nextNewline) {
        snippet.prepend(QLatin1Char('\n'));
    } else {
        if (!prevNewline) snippet.prepend(QLatin1Char('\n'));
        snippet.append(QLatin1Char('\n'));
    }

    const paper::NodeEdit edit = paper::NodeEditor::insertAfter(
        activeModel()->source(), node, snippet, QStringLiteral("visual-insert"));
    if (!edit.ok) {
        setStatus(edit.error);
        return;
    }
    int cursor = -1;
    const QString updated = paper::NodeEditor::applyEdits(
        activeModel()->source(), QVector<paper::NodeEdit>{edit}, &cursor);
    activeModel()->replaceAll(updated, QStringLiteral("visual-insert"));
    markDirty();
    m_sourceEditor->setSourceSilently(updated);
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(qBound(0, cursor, updated.size()));
    m_sourceEditor->setTextCursor(c);
    m_visualEditor->renderProjection();
    m_visualEditor->highlightNode(QString());
    onHealthCheck();
    setStatus(QStringLiteral("已在节点后插入 %1（可撤销）").arg(kind));
}

void MainWindow::onVisualNodeSelected(const QString& nodeId) {
    const paper::AstNode* node = activeModel()->sourceMap().nodeById(nodeId);
    if (!node) {
        setStatus(QStringLiteral("未选中节点"));
        return;
    }
    const paper::NodeCapability cap =
        paper::NodeEditor::capability(node, activeModel()->source());
    const QString ability = cap.textEditable
                                ? QStringLiteral("可编辑文本")
                                : (cap.rawEditable ? QStringLiteral("可编辑原始 LaTeX")
                                                   : (cap.propertiesEditable
                                                          ? QStringLiteral("仅属性可编辑")
                                                          : cap.reason));
    QString hint;
    if (node->type == paper::NodeType::Table || node->type == paper::NodeType::Image) {
        hint = QStringLiteral("　受保护对象：双击改列宽/尺寸；编辑单元格内容请右键「在源码中显示」");
    }
    setStatus(QStringLiteral("节点：%1 · %2%3")
                  .arg(paper::NodeEditor::describeNode(node), ability, hint));
}

void MainWindow::onCursorNodeChanged(const QString& nodeId) {
    if (!m_wordShell) return;
    if (nodeId.isEmpty()) {
        m_wordShell->setNodeHint(QStringLiteral("普通文本：可直接打字；受保护对象请双击编辑"));
        return;
    }
    const paper::AstNode* node = activeModel()->sourceMap().nodeById(nodeId);
    if (!node) return;
    const paper::NodeCapability cap =
        paper::NodeEditor::capability(node, activeModel()->source());
    QString ability;
    if (cap.textEditable) ability = QStringLiteral("可直接打字 / 双击编辑");
    else if (cap.rawEditable) ability = QStringLiteral("双击编辑原始 LaTeX");
    else if (cap.propertiesEditable) ability = QStringLiteral("双击编辑属性");
    else ability = cap.reason;
    m_wordShell->setNodeHint(QStringLiteral("%1 · %2")
                                 .arg(paper::NodeEditor::describeNode(node), ability));
}

void MainWindow::onVisualFindRequested(const QString& text, bool backward) {
    if (text.isEmpty()) return;
    if (activeController()->mode() != paper::EditMode::Visual) setViewMode(1);
    if (!m_visualEditor->findText(text, backward)) {
        setStatus(QStringLiteral("未找到：") + text);
    }
}

void MainWindow::onVisualReplaceRequested(const QString& find, const QString& replacement) {
    if (find.isEmpty()) return;
    if (activeController()->mode() != paper::EditMode::Visual) setViewMode(1);
    if (!m_visualEditor->findText(find, false)) {
        setStatus(QStringLiteral("未找到：") + find);
        return;
    }
    QTextCursor c = m_visualEditor->textCursor();
    c.insertText(replacement);  // 经 VisualEditor::syncDocumentToSource 统一回写源码
    m_visualEditor->setTextCursor(c);
    setStatus(QStringLiteral("已替换一处（可撤销）"));
}

void MainWindow::onVisualReplaceAllRequested(const QString& find, const QString& replacement) {
    if (find.isEmpty()) return;
    const QString source = activeModel()->source();
    const int count = source.count(find);
    if (count == 0) {
        setStatus(QStringLiteral("未找到：") + find);
        return;
    }
    const QString updated = QString(source).replace(find, replacement);
    activeModel()->replaceAll(updated, QStringLiteral("replace-all"));
    m_sourceEditor->setSourceSilently(updated);
    m_visualEditor->renderProjection();
    markDirty();
    onHealthCheck();
    refreshAllPanels();
    setStatus(QStringLiteral("已替换 %1 处（可撤销）").arg(count));
}

void MainWindow::onInsertCrossRef() {
    paper::DocumentModel* model = activeModel();
    const paper::StructureTree tree =
        paper::StructureConverter::fromAst(model->ast(), model->source());
    QStringList keys;
    for (paper::StructureNode* node : tree.nodesWithRole(paper::StructureRole::Label)) {
        const QString key = node->props.value(QStringLiteral("key")).toString();
        if (!key.isEmpty() && !keys.contains(key)) keys.append(key);
    }
    for (paper::StructureNode* node : tree.nodesWithRole(paper::StructureRole::Figure)) {
        const QString key = node->props.value(QStringLiteral("key")).toString();
        if (!key.isEmpty() && !keys.contains(key)) keys.append(key);
    }
    if (keys.isEmpty()) {
        setStatus(QStringLiteral("文档中尚无可用于交叉引用的 \\label"));
        return;
    }
    paper::CrossRefDialog dialog(keys, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString key = dialog.selectedKey();
    if (key.isEmpty()) return;
    if (activeController()->mode() != paper::EditMode::Visual) setViewMode(1);
    m_visualEditor->insertLatexSnippet(QStringLiteral("\\ref{%1}").arg(key));
    setStatus(QStringLiteral("已插入交叉引用 \\ref{%1}").arg(key));
}

void MainWindow::onEditImageSize() {
    if (activeController()->mode() != paper::EditMode::Visual) setViewMode(1);
    setStatus(QStringLiteral("请在图片芯片上双击，或按 F2 打开尺寸编辑"));
    onEditCurrentNode();
}

void MainWindow::onShowNodeInSource(int sourceOffset) {
    setViewMode(0);
    QTextCursor c = m_sourceEditor->textCursor();
    c.setPosition(qBound(0, sourceOffset, activeModel()->source().size()));
    m_sourceEditor->setTextCursor(c);
    m_sourceEditor->setFocus();
    setStatus(QStringLiteral("已在源码中定位到该节点"));
}

void MainWindow::onVisualMessage(const QString& message) {
    setStatus(message);
}

void MainWindow::onEditCurrentNode() {
    QString id;
    if (activeController()->mode() == paper::EditMode::Source) {
        const paper::AstNode* n =
            activeModel()->sourceMap().nodeAtSource(m_sourceEditor->textCursor().position());
        if (n) id = n->id;
    } else {
        // 光标停在受保护芯片右侧时，nodeIdAtViewPos 会返回后一个文本节点；
        // 优先取前一个非文本节点，确保 Ribbon「编辑节点…」命中芯片本身。
        const int pos = m_visualEditor->textCursor().position();
        id = m_visualEditor->nodeIdAtViewPos(pos);
        const paper::AstNode* n = activeModel()->sourceMap().nodeById(id);
        if ((!n || n->type == paper::NodeType::Text) && pos > 0) {
            const QString prev = m_visualEditor->nodeIdAtViewPos(pos - 1);
            const paper::AstNode* pn = activeModel()->sourceMap().nodeById(prev);
            if (pn && pn->type != paper::NodeType::Text) id = prev;
        }
    }
    if (id.isEmpty()) {
        setStatus(QStringLiteral("当前位置没有可编辑节点"));
        return;
    }
    onVisualEditRequested(id, QPoint());
}

void MainWindow::onInsertCurrentNode() {
    QString id;
    if (activeController()->mode() == paper::EditMode::Source) {
        const paper::AstNode* n =
            activeModel()->sourceMap().nodeAtSource(m_sourceEditor->textCursor().position());
        if (n) id = n->id;
    } else {
        const int pos = m_visualEditor->textCursor().position();
        id = m_visualEditor->nodeIdAtViewPos(pos);
        const paper::AstNode* n = activeModel()->sourceMap().nodeById(id);
        if ((!n || n->type == paper::NodeType::Text) && pos > 0) {
            const QString prev = m_visualEditor->nodeIdAtViewPos(pos - 1);
            const paper::AstNode* pn = activeModel()->sourceMap().nodeById(prev);
            if (pn && pn->type != paper::NodeType::Text) id = prev;
        }
    }
    if (id.isEmpty()) {
        setStatus(QStringLiteral("当前位置没有可插入的节点"));
        return;
    }
    onVisualInsertRequested(id, QPoint());
}

void MainWindow::onPdfLocationRequested(int line, int column) {
    const QString source = activeModel()->source();
    int offset = 0;
    for (int current = 1; current < line && offset < source.size(); ++current) {
        const int newline = source.indexOf(QChar('\n'), offset);
        if (newline < 0) {
            offset = source.size();
            break;
        }
        offset = newline + 1;
    }
    offset = qBound(0, offset + qMax(0, column - 1), source.size());

    if (m_lastMode == 1) {
        // Word 壳内反定位：留在 Word，滚到对应投影位置并高亮节点。
        const int projPos = activeController()->switchToVisual(offset);
        m_visualEditor->renderProjection(projPos);
        const QString nodeId = m_visualEditor->nodeIdAtViewPos(
            qMin(projPos, m_visualEditor->document()->characterCount() - 1));
        m_visualEditor->highlightNode(nodeId);
        m_visualEditor->setFocus();
        setStatus(QStringLiteral("已在 Word 中定位（点「在源码中显示」查看源码行）"));
        return;
    }
    activeController()->switchToSource(offset);
    QTextCursor cursor = m_sourceEditor->textCursor();
    cursor.setPosition(offset);
    m_sourceEditor->setTextCursor(cursor);
    m_sourceEditor->setFocus();
}
