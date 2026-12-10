#include "AppSettings.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include "AppPaths.h"

namespace paper {

AppConfig AppConfig::defaults() {
    AppConfig config;
    config.tectonicPath.clear();
    config.enabledSources = {QStringLiteral("crossref"), QStringLiteral("arxiv"),
                             QStringLiteral("openalex"), QStringLiteral("pubmed")};
    config.cacheTtlHours = 1;
    config.compileTimeoutSec = 300;
    config.libraryPath = defaultLibraryPath();
    config.libraryScope = LibraryScopeMode::Project;
    config.autoSaveEnabled = true;
    config.autoSaveIntervalSec = 60;
    config.seedDemoEntries = true;
    config.visualLineHeight = 1.6;
    config.visualParagraphBottomPx = 4;
    config.visualFirstLineIndentChars = 2;
    config.pageMarginCm = 2.54;
    config.enableTableCellEdit = true;
    config.enableRevisionCompare = true;
    config.enableSpellCheck = false;
    config.syncBackend = QStringLiteral("local");
    config.syncRootDir.clear();
    config.syncTimeoutMs = 15000;
    config.webdavUrl.clear();
    config.webdavUsername.clear();
    config.webdavPassword.clear();
    config.webdavBearerToken.clear();
    config.webdavIgnoreSslErrors = false;
    config.s3Endpoint.clear();
    config.s3Region = QStringLiteral("us-east-1");
    config.s3Bucket.clear();
    config.s3AccessKey.clear();
    config.s3SecretKey.clear();
    config.s3SessionToken.clear();
    config.s3Prefix.clear();
    config.s3UsePathStyle = true;
    config.s3IgnoreSslErrors = false;
    config.collaborationEnabled = false;
    config.collaborationUrl.clear();
    config.collaborationToken.clear();
    config.collaborationUserId.clear();
    config.collaborationDisplayName.clear();
    config.collaborationColor = QStringLiteral("#4f8cff");
    config.collaborationPollSec = 3;
    config.collaborationIgnoreSslErrors = false;
    config.collaborationRealtime = true;
    config.autoUpdateEnabled = true;
    config.updateManifestUrl.clear();
    config.updateCheckHours = 24;
    config.editorSplitRatio = QStringLiteral("5000:5000");
    config.viewMode = 0;
    config.comparePaneCollapsed = false;
    config.sideDockWidth = 460;
    config.latexShellSplitRatio = QStringLiteral("2200:7800");
    config.latexEditorLogRatio = QStringLiteral("7200:2800");
    config.wordShellNavRatio = QStringLiteral("1800:8200");
    config.pandocPath.clear();
    config.gbtAuthorLimit = 3;
    config.gbtSpaceBeforeMarker = true;
    config.gbtEtAl = QStringLiteral("等");
    config.gbtWebAccessDate = true;
    config.stylesDir = QFileInfo(defaultLibraryPath()).absoluteDir()
                           .absoluteFilePath(QStringLiteral("styles"));
    config.engineProfile = QStringLiteral("tectonic");
    config.enginePath.clear();
    config.encoding = QStringLiteral("UTF-8");
    config.editorFont.clear();
    config.colorScheme = QStringLiteral("modern");
    config.themeMode = 0;
    config.spellLanguage = QStringLiteral("zh_CN");
    config.autoRestoreBuffer = true;
    config.enableCompletion = true;
    config.enableFolding = true;
    config.enableLint = true;
    config.showSymbolPanel = false;
    return config;
}

QString AppConfig::defaultLibraryPath() {
    // 6.1.2：文献库与配置放在同一个用户可见目录（%APPDATA%\Thesium 或便携目录）。
    return apppaths::libraryPath();
}

QString AppConfig::defaultCachePath() {
    return apppaths::cachePath();
}

AppConfig AppConfig::load() {
    // 显式指定 INI 路径，不依赖组织名推导出的嵌套目录。
    QSettings settings(apppaths::settingsFile(), QSettings::IniFormat);
    return loadFrom(settings);
}

AppConfig AppConfig::loadFrom(QSettings& settings) {
    AppConfig config = defaults();
    config.tectonicPath = settings.value(QStringLiteral("tectonic/path"), config.tectonicPath).toString();
    if (settings.contains(QStringLiteral("online/sources"))) {
        config.enabledSources = settings.value(QStringLiteral("online/sources")).toStringList();
    }
    config.cacheTtlHours = settings.value(QStringLiteral("online/cacheTtlHours"), config.cacheTtlHours).toInt();
    config.compileTimeoutSec = settings.value(QStringLiteral("compile/timeoutSec"), config.compileTimeoutSec).toInt();
    config.libraryPath = settings.value(QStringLiteral("library/path"), config.libraryPath).toString();
    const QString scope = settings.value(QStringLiteral("library/scope"),
                                         QStringLiteral("project")).toString();
    config.libraryScope = scope == QStringLiteral("global")
                              ? LibraryScopeMode::Global : LibraryScopeMode::Project;
    config.autoSaveEnabled = settings.value(QStringLiteral("autosave/enabled"),
                                            config.autoSaveEnabled).toBool();
    config.autoSaveIntervalSec = settings.value(QStringLiteral("autosave/intervalSec"),
                                                config.autoSaveIntervalSec).toInt();
    config.seedDemoEntries = settings.value(QStringLiteral("library/seedDemoEntries"),
                                            config.seedDemoEntries).toBool();
    config.visualLineHeight = settings.value(QStringLiteral("layout/visualLineHeight"),
                                             config.visualLineHeight).toDouble();
    config.visualParagraphBottomPx = settings.value(QStringLiteral("layout/paragraphBottomPx"),
                                                    config.visualParagraphBottomPx).toInt();
    config.visualFirstLineIndentChars =
        settings.value(QStringLiteral("layout/firstLineIndentChars"),
                       config.visualFirstLineIndentChars).toInt();
    config.pageMarginCm = settings.value(QStringLiteral("layout/pageMarginCm"),
                                         config.pageMarginCm).toDouble();
    config.enableTableCellEdit = settings.value(QStringLiteral("features/tableCellEdit"),
                                                config.enableTableCellEdit).toBool();
    config.enableRevisionCompare = settings.value(QStringLiteral("features/revisionCompare"),
                                                  config.enableRevisionCompare).toBool();
    config.enableSpellCheck = settings.value(QStringLiteral("features/spellCheck"),
                                             config.enableSpellCheck).toBool();
    config.syncBackend = settings.value(QStringLiteral("sync/backend"), config.syncBackend).toString();
    config.syncRootDir = settings.value(QStringLiteral("sync/rootDir"), config.syncRootDir).toString();
    config.syncTimeoutMs = settings.value(QStringLiteral("sync/timeoutMs"), config.syncTimeoutMs).toInt();
    config.webdavUrl = settings.value(QStringLiteral("sync/webdav/url"), config.webdavUrl).toString();
    config.webdavUsername = settings.value(QStringLiteral("sync/webdav/username"), config.webdavUsername).toString();
    config.webdavPassword = settings.value(QStringLiteral("sync/webdav/password"), config.webdavPassword).toString();
    config.webdavBearerToken = settings.value(QStringLiteral("sync/webdav/token"), config.webdavBearerToken).toString();
    config.webdavIgnoreSslErrors = settings.value(QStringLiteral("sync/webdav/ignoreSslErrors"),
                                                  config.webdavIgnoreSslErrors).toBool();
    config.s3Endpoint = settings.value(QStringLiteral("sync/s3/endpoint"), config.s3Endpoint).toString();
    config.s3Region = settings.value(QStringLiteral("sync/s3/region"), config.s3Region).toString();
    config.s3Bucket = settings.value(QStringLiteral("sync/s3/bucket"), config.s3Bucket).toString();
    config.s3AccessKey = settings.value(QStringLiteral("sync/s3/accessKey"), config.s3AccessKey).toString();
    config.s3SecretKey = settings.value(QStringLiteral("sync/s3/secretKey"), config.s3SecretKey).toString();
    config.s3SessionToken = settings.value(QStringLiteral("sync/s3/sessionToken"), config.s3SessionToken).toString();
    config.s3Prefix = settings.value(QStringLiteral("sync/s3/prefix"), config.s3Prefix).toString();
    config.s3UsePathStyle = settings.value(QStringLiteral("sync/s3/pathStyle"), config.s3UsePathStyle).toBool();
    config.s3IgnoreSslErrors = settings.value(QStringLiteral("sync/s3/ignoreSslErrors"),
                                              config.s3IgnoreSslErrors).toBool();

    config.collaborationEnabled = settings.value(QStringLiteral("collab/enabled"),
                                                 config.collaborationEnabled).toBool();
    config.collaborationUrl = settings.value(QStringLiteral("collab/url"), config.collaborationUrl).toString();
    config.collaborationToken = settings.value(QStringLiteral("collab/token"), config.collaborationToken).toString();
    config.collaborationUserId = settings.value(QStringLiteral("collab/userId"), config.collaborationUserId).toString();
    config.collaborationDisplayName = settings.value(QStringLiteral("collab/displayName"),
                                                     config.collaborationDisplayName).toString();
    config.collaborationColor = settings.value(QStringLiteral("collab/color"), config.collaborationColor).toString();
    config.collaborationPollSec = settings.value(QStringLiteral("collab/pollSec"),
                                                 config.collaborationPollSec).toInt();
    config.collaborationIgnoreSslErrors = settings.value(QStringLiteral("collab/ignoreSslErrors"),
                                                         config.collaborationIgnoreSslErrors).toBool();
    config.collaborationRealtime = settings.value(QStringLiteral("collab/realtime"),
                                                  config.collaborationRealtime).toBool();

    config.autoUpdateEnabled = settings.value(QStringLiteral("update/autoCheck"),
                                              config.autoUpdateEnabled).toBool();
    config.updateManifestUrl = settings.value(QStringLiteral("update/manifestUrl"),
                                              config.updateManifestUrl).toString();
    config.updateCheckHours = settings.value(QStringLiteral("update/checkHours"),
                                             config.updateCheckHours).toInt();
    config.editorSplitRatio = settings.value(QStringLiteral("layout/editorSplitRatio"),
                                             config.editorSplitRatio).toString();
    // v5.1 的 viewMode=2（对照分屏）迁移为 v5.2 代码模式（源码 + 可视化对照）。
    const int rawViewMode = settings.value(QStringLiteral("layout/viewMode"),
                                           config.viewMode).toInt();
    config.viewMode = (rawViewMode == 0 || rawViewMode == 1) ? rawViewMode : 0;
    config.comparePaneCollapsed = settings.value(QStringLiteral("layout/comparePaneCollapsed"),
                                                  config.comparePaneCollapsed).toBool();
    config.sideDockWidth = settings.value(QStringLiteral("layout/sideDockWidth"),
                                          config.sideDockWidth).toInt();
    config.latexShellSplitRatio = settings.value(QStringLiteral("layout/latexShellSplitRatio"),
                                                 config.latexShellSplitRatio).toString();
    config.latexEditorLogRatio = settings.value(QStringLiteral("layout/latexEditorLogRatio"),
                                                config.latexEditorLogRatio).toString();
    config.latexTriPaneRatio = settings.value(QStringLiteral("layout/latexTriPaneRatio"),
                                              config.latexTriPaneRatio).toString();
    config.latexTriPaneEnabled = settings.value(QStringLiteral("layout/latexTriPaneEnabled"),
                                                config.latexTriPaneEnabled).toBool();
    config.wordShellNavRatio = settings.value(QStringLiteral("layout/wordShellNavRatio"),
                                              config.wordShellNavRatio).toString();
    config.pandocPath = settings.value(QStringLiteral("convert/pandocPath"),
                                       config.pandocPath).toString();
    config.gbtAuthorLimit = settings.value(QStringLiteral("citation/gbtAuthorLimit"),
                                           config.gbtAuthorLimit).toInt();
    config.gbtSpaceBeforeMarker = settings.value(QStringLiteral("citation/gbtSpaceBeforeMarker"),
                                                 config.gbtSpaceBeforeMarker).toBool();
    config.gbtEtAl = settings.value(QStringLiteral("citation/gbtEtAl"),
                                    config.gbtEtAl).toString();
    config.gbtWebAccessDate = settings.value(QStringLiteral("citation/gbtWebAccessDate"),
                                             config.gbtWebAccessDate).toBool();
    config.stylesDir = settings.value(QStringLiteral("citation/stylesDir"),
                                      config.stylesDir).toString();
    config.engineProfile = settings.value(QStringLiteral("engine/profile"),
                                          config.engineProfile).toString();
    config.enginePath = settings.value(QStringLiteral("engine/path"),
                                       config.enginePath).toString();
    config.bundleCacheDir = settings.value(QStringLiteral("engine/bundleCacheDir"),
                                           config.bundleCacheDir).toString();
    config.bundleMirrorUrl = settings.value(QStringLiteral("engine/bundleMirrorUrl"),
                                            config.bundleMirrorUrl).toString();
    config.bundleOffline = settings.value(QStringLiteral("engine/bundleOffline"),
                                          config.bundleOffline).toBool();
    config.encoding = settings.value(QStringLiteral("engine/encoding"),
                                     config.encoding).toString();
    config.editorFont = settings.value(QStringLiteral("editor/font"),
                                       config.editorFont).toString();
    config.colorScheme = settings.value(QStringLiteral("ui/colorScheme"),
                                        config.colorScheme).toString();
    config.themeMode = qBound(0, settings.value(QStringLiteral("ui/themeMode"),
                                                config.themeMode).toInt(), 2);
    config.spellLanguage = settings.value(QStringLiteral("editor/spellLanguage"),
                                          config.spellLanguage).toString();
    config.autoRestoreBuffer = settings.value(QStringLiteral("editor/autoRestoreBuffer"),
                                              config.autoRestoreBuffer).toBool();
    config.enableCompletion = settings.value(QStringLiteral("editor/completion"),
                                             config.enableCompletion).toBool();
    config.enableFolding = settings.value(QStringLiteral("editor/folding"),
                                          config.enableFolding).toBool();
    config.enableLint = settings.value(QStringLiteral("editor/lint"),
                                       config.enableLint).toBool();
    config.showSymbolPanel = settings.value(QStringLiteral("editor/showSymbolPanel"),
                                            config.showSymbolPanel).toBool();
    return config;
}

void AppConfig::save() const {
    QSettings settings(apppaths::settingsFile(), QSettings::IniFormat);
    saveTo(settings);
    settings.sync();
}

void AppConfig::saveTo(QSettings& settings) const {
    settings.setValue(QStringLiteral("tectonic/path"), tectonicPath);
    settings.setValue(QStringLiteral("online/sources"), enabledSources);
    settings.setValue(QStringLiteral("online/cacheTtlHours"), cacheTtlHours);
    settings.setValue(QStringLiteral("compile/timeoutSec"), compileTimeoutSec);
    settings.setValue(QStringLiteral("library/path"), libraryPath);
    settings.setValue(QStringLiteral("library/scope"),
                      libraryScope == LibraryScopeMode::Global
                          ? QStringLiteral("global") : QStringLiteral("project"));
    settings.setValue(QStringLiteral("autosave/enabled"), autoSaveEnabled);
    settings.setValue(QStringLiteral("autosave/intervalSec"), autoSaveIntervalSec);
    settings.setValue(QStringLiteral("library/seedDemoEntries"), seedDemoEntries);
    settings.setValue(QStringLiteral("layout/visualLineHeight"), visualLineHeight);
    settings.setValue(QStringLiteral("layout/paragraphBottomPx"), visualParagraphBottomPx);
    settings.setValue(QStringLiteral("layout/firstLineIndentChars"), visualFirstLineIndentChars);
    settings.setValue(QStringLiteral("layout/pageMarginCm"), pageMarginCm);
    settings.setValue(QStringLiteral("features/tableCellEdit"), enableTableCellEdit);
    settings.setValue(QStringLiteral("features/revisionCompare"), enableRevisionCompare);
    settings.setValue(QStringLiteral("features/spellCheck"), enableSpellCheck);
    settings.setValue(QStringLiteral("sync/backend"), syncBackend);
    settings.setValue(QStringLiteral("sync/rootDir"), syncRootDir);
    settings.setValue(QStringLiteral("sync/timeoutMs"), syncTimeoutMs);
    settings.setValue(QStringLiteral("sync/webdav/url"), webdavUrl);
    settings.setValue(QStringLiteral("sync/webdav/username"), webdavUsername);
    settings.setValue(QStringLiteral("sync/webdav/password"), webdavPassword);
    settings.setValue(QStringLiteral("sync/webdav/token"), webdavBearerToken);
    settings.setValue(QStringLiteral("sync/webdav/ignoreSslErrors"), webdavIgnoreSslErrors);
    settings.setValue(QStringLiteral("sync/s3/endpoint"), s3Endpoint);
    settings.setValue(QStringLiteral("sync/s3/region"), s3Region);
    settings.setValue(QStringLiteral("sync/s3/bucket"), s3Bucket);
    settings.setValue(QStringLiteral("sync/s3/accessKey"), s3AccessKey);
    settings.setValue(QStringLiteral("sync/s3/secretKey"), s3SecretKey);
    settings.setValue(QStringLiteral("sync/s3/sessionToken"), s3SessionToken);
    settings.setValue(QStringLiteral("sync/s3/prefix"), s3Prefix);
    settings.setValue(QStringLiteral("sync/s3/pathStyle"), s3UsePathStyle);
    settings.setValue(QStringLiteral("sync/s3/ignoreSslErrors"), s3IgnoreSslErrors);
    settings.setValue(QStringLiteral("collab/enabled"), collaborationEnabled);
    settings.setValue(QStringLiteral("collab/url"), collaborationUrl);
    settings.setValue(QStringLiteral("collab/token"), collaborationToken);
    settings.setValue(QStringLiteral("collab/userId"), collaborationUserId);
    settings.setValue(QStringLiteral("collab/displayName"), collaborationDisplayName);
    settings.setValue(QStringLiteral("collab/color"), collaborationColor);
    settings.setValue(QStringLiteral("collab/pollSec"), collaborationPollSec);
    settings.setValue(QStringLiteral("collab/ignoreSslErrors"), collaborationIgnoreSslErrors);
    settings.setValue(QStringLiteral("collab/realtime"), collaborationRealtime);
    settings.setValue(QStringLiteral("update/autoCheck"), autoUpdateEnabled);
    settings.setValue(QStringLiteral("update/manifestUrl"), updateManifestUrl);
    settings.setValue(QStringLiteral("update/checkHours"), updateCheckHours);
    settings.setValue(QStringLiteral("layout/editorSplitRatio"), editorSplitRatio);
    settings.setValue(QStringLiteral("layout/viewMode"), viewMode == 1 ? 1 : 0);
    settings.setValue(QStringLiteral("layout/comparePaneCollapsed"), comparePaneCollapsed);
    settings.setValue(QStringLiteral("layout/sideDockWidth"), sideDockWidth);
    settings.setValue(QStringLiteral("layout/latexShellSplitRatio"), latexShellSplitRatio);
    settings.setValue(QStringLiteral("layout/latexEditorLogRatio"), latexEditorLogRatio);
    settings.setValue(QStringLiteral("layout/latexTriPaneRatio"), latexTriPaneRatio);
    settings.setValue(QStringLiteral("layout/latexTriPaneEnabled"), latexTriPaneEnabled);
    settings.setValue(QStringLiteral("layout/wordShellNavRatio"), wordShellNavRatio);
    settings.setValue(QStringLiteral("convert/pandocPath"), pandocPath);
    settings.setValue(QStringLiteral("citation/gbtAuthorLimit"), gbtAuthorLimit);
    settings.setValue(QStringLiteral("citation/gbtSpaceBeforeMarker"), gbtSpaceBeforeMarker);
    settings.setValue(QStringLiteral("citation/gbtEtAl"), gbtEtAl);
    settings.setValue(QStringLiteral("citation/gbtWebAccessDate"), gbtWebAccessDate);
    settings.setValue(QStringLiteral("citation/stylesDir"), stylesDir);
    settings.setValue(QStringLiteral("engine/profile"), engineProfile);
    settings.setValue(QStringLiteral("engine/path"), enginePath);
    settings.setValue(QStringLiteral("engine/bundleCacheDir"), bundleCacheDir);
    settings.setValue(QStringLiteral("engine/bundleMirrorUrl"), bundleMirrorUrl);
    settings.setValue(QStringLiteral("engine/bundleOffline"), bundleOffline);
    settings.setValue(QStringLiteral("engine/encoding"), encoding);
    settings.setValue(QStringLiteral("editor/font"), editorFont);
    settings.setValue(QStringLiteral("ui/colorScheme"), colorScheme);
    settings.setValue(QStringLiteral("ui/themeMode"), themeMode);
    settings.setValue(QStringLiteral("editor/spellLanguage"), spellLanguage);
    settings.setValue(QStringLiteral("editor/autoRestoreBuffer"), autoRestoreBuffer);
    settings.setValue(QStringLiteral("editor/completion"), enableCompletion);
    settings.setValue(QStringLiteral("editor/folding"), enableFolding);
    settings.setValue(QStringLiteral("editor/lint"), enableLint);
    settings.setValue(QStringLiteral("editor/showSymbolPanel"), showSymbolPanel);
    settings.sync();
}

} // namespace paper
