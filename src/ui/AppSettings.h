#pragma once

#include <QString>
#include <QStringList>

class QSettings;

namespace paper {

/** 文献库作用域：全局共享 or 每个项目目录独立（.paperstudio/）。 */
enum class LibraryScopeMode { Global, Project };

/** 应用配置：QSettings 持久化，默认值与路径推导集中在这里。 */
struct AppConfig {
    QString tectonicPath;                    // 空 = 自动探测 / PATH
    QStringList enabledSources;              // crossref / arxiv / openalex / pubmed
    int cacheTtlHours = 1;
    int compileTimeoutSec = 300;
    QString libraryPath;
    LibraryScopeMode libraryScope = LibraryScopeMode::Project;
    bool autoSaveEnabled = true;
    int autoSaveIntervalSec = 60;
    bool seedDemoEntries = true;             // v5.5: 内置演示文献条目按 key 幂等补齐

    // ---- v4.0 同步 / 协作 / 更新 ----
    QString syncBackend = QStringLiteral("local");  // local / webdav / s3
    QString syncRootDir;                     // local 后端目录
    int syncTimeoutMs = 15000;
    QString webdavUrl;
    QString webdavUsername;
    QString webdavPassword;
    QString webdavBearerToken;
    bool webdavIgnoreSslErrors = false;
    QString s3Endpoint;
    QString s3Region = QStringLiteral("us-east-1");
    QString s3Bucket;
    QString s3AccessKey;
    QString s3SecretKey;
    QString s3SessionToken;
    QString s3Prefix;
    bool s3UsePathStyle = true;
    bool s3IgnoreSslErrors = false;

    bool collaborationEnabled = false;
    QString collaborationUrl;
    QString collaborationToken;
    QString collaborationUserId;
    QString collaborationDisplayName;
    QString collaborationColor = QStringLiteral("#4f8cff");
    int collaborationPollSec = 3;
    bool collaborationIgnoreSslErrors = false;
    bool collaborationRealtime = true;       // v5.0: WebSocket 实时协作（关则退回 HTTP 轮询）

    bool autoUpdateEnabled = true;
    QString updateManifestUrl;
    int updateCheckHours = 24;

    // ---- v5.2 布局（跨重启持久化；v5.3 兼容保留） ----
    QString editorSplitRatio = QStringLiteral("5000:5000"); // 旧上下比例，万分比 "a:b"
    int viewMode = 0;                    // v5.3: 0 LaTeX IDE 壳 / 1 Word 壳（与 v5.2 语义兼容）
    bool comparePaneCollapsed = false;   // deprecated：v5.2 对照窗格状态，继续读写以兼容旧配置
    int sideDockWidth = 460;             // 共享文献/PDF 面板宽度(px)

    // ---- v5.3 双 Shell + 转换 ----
    QString latexShellSplitRatio = QStringLiteral("2200:7800"); // 左大纲:中源码，万分比
    QString latexEditorLogRatio = QStringLiteral("7200:2800");  // 源码:底部日志，万分比
    QString latexTriPaneRatio = QStringLiteral("5000:5000");    // 源码:PDF 双栏，万分比
    bool latexTriPaneEnabled = true;                            // v5.6 源码+PDF 三栏开关
    QString wordShellNavRatio = QStringLiteral("1800:8200");    // 左章节导航:纸张区，万分比
    QString pandocPath;                  // 空 = 随包 tools/pandoc/windows/pandoc.exe 或 PATH

    // ---- v5.5 排版 ----
    double visualLineHeight = 1.6;       // 可视化纸张行距（仅视觉，不改源码）
    int visualParagraphBottomPx = 4;     // 段后间距（px）
    int visualFirstLineIndentChars = 2;  // 正文首行缩进字符数（仅视觉）
    double pageMarginCm = 2.54;          // 纸张页边距，写入 \geometry
    bool enableTableCellEdit = true;     // 受控表格单元格编辑
    bool enableRevisionCompare = true;   // 文档比较与块级接受/拒绝
    bool enableSpellCheck = false;       // 轻量英文拼写提示（默认关闭，避免干扰中文论文）

    // ---- v6.1 文献格式与样式管理 ----
    int gbtAuthorLimit = 3;
    bool gbtSpaceBeforeMarker = true;
    QString gbtEtAl = QStringLiteral("等");
    bool gbtWebAccessDate = true;
    QString stylesDir;

    // ---- v6.1 编辑器与引擎配置（TeXstudio 映射） ----
    QString engineProfile = QStringLiteral("tectonic");
    QString enginePath;
    // ---- 6.1.2 宏包缓存与镜像（P2-12 / P2-13）----
    QString bundleCacheDir;       // 空 = 引擎默认（Tectonic 用户缓存目录）
    QString bundleMirrorUrl;      // 空 = 官方默认 bundle；否则作为 --bundle 传入
    bool bundleOffline = false;   // 仅使用本地缓存（--only-cached）
    QString encoding = QStringLiteral("UTF-8");
    QString editorFont;
    QString colorScheme = QStringLiteral("modern");
    // ---- v6.1.6 界面主题：0 亮色 / 1 暗色 / 2 跟随系统 ----
    int themeMode = 0;
    QString spellLanguage = QStringLiteral("zh_CN");
    bool autoRestoreBuffer = true;
    bool enableCompletion = true;
    bool enableFolding = true;
    bool enableLint = true;
    bool showSymbolPanel = false;

    static AppConfig defaults();
    static QString defaultLibraryPath();
    static QString defaultCachePath();

    static AppConfig load();
    static AppConfig loadFrom(QSettings& settings);
    void save() const;
    void saveTo(QSettings& settings) const;
};

} // namespace paper
