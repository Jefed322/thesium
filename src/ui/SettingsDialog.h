#pragma once

#include <QDialog>

#include "AppSettings.h"

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;

namespace paper {

/** 设置页：常规 / 编辑器 / 编译与引擎 / 快捷键与宏 / 同步后端 / 协作 / 自动更新。 */
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const AppConfig& config, QWidget* parent = nullptr);

    AppConfig config() const;

    /** 直接打开某个页签（0 常规 / 2 编译与引擎 …）。 */
    void setCurrentTab(int index);

private Q_SLOTS:
    void browseTectonic();
    void browsePandoc();
    void browseLibrary();
    void browseSyncRoot();
    void detectInstalledEngines();
    void onSyncBackendChanged(int index);
    void restoreDefaults();

private:
    /** 档案切换后，Tectonic 专属配置（缓存/镜像/离线）只在 Tectonic 下可用。 */
    void updateEngineProfileUi();
    QWidget* createGeneralTab(const AppConfig& config);
    QWidget* createEditorTab(const AppConfig& config);
    QWidget* createEngineTab(const AppConfig& config);
    QWidget* createKeymapTab();
    QWidget* createSyncTab(const AppConfig& config);
    QWidget* createCollaborationTab(const AppConfig& config);
    QWidget* createUpdateTab(const AppConfig& config);

    QTabWidget* m_tabs = nullptr;

    // 常规
    QComboBox* m_themeMode = nullptr;
    QLineEdit* m_tectonicEdit = nullptr;
    QLineEdit* m_pandocEdit = nullptr;
    QLineEdit* m_libraryEdit = nullptr;
    QComboBox* m_libraryScope = nullptr;
    QCheckBox* m_autoSave = nullptr;
    QSpinBox* m_autoSaveInterval = nullptr;
    QSpinBox* m_cacheTtl = nullptr;
    QSpinBox* m_compileTimeout = nullptr;
    QCheckBox* m_sources[4] = {};

    // 编辑器
    QLineEdit* m_editorFont = nullptr;
    QComboBox* m_colorScheme = nullptr;
    QComboBox* m_spellLanguage = nullptr;
    QCheckBox* m_autoRestore = nullptr;
    QCheckBox* m_completion = nullptr;
    QCheckBox* m_folding = nullptr;
    QCheckBox* m_lint = nullptr;
    QCheckBox* m_symbolPanel = nullptr;

    // 编译与引擎
    QComboBox* m_engineProfile = nullptr;
    QLineEdit* m_enginePath = nullptr;
    QComboBox* m_encoding = nullptr;
    QSpinBox* m_gbtAuthorLimit = nullptr;
    QCheckBox* m_gbtMarkerSpace = nullptr;
    QLineEdit* m_gbtEtAl = nullptr;
    QCheckBox* m_gbtWebDate = nullptr;
    QLineEdit* m_stylesDir = nullptr;
    QLineEdit* m_bundleCacheDir = nullptr;
    QLineEdit* m_bundleMirror = nullptr;
    QCheckBox* m_bundleOffline = nullptr;
    QWidget* m_tectonicOnlyBox = nullptr;   // 缓存 / 镜像 / 离线：仅 Tectonic 档案有效

    // 同步
    QComboBox* m_syncBackend = nullptr;
    QStackedWidget* m_syncPages = nullptr;
    QLineEdit* m_syncRootEdit = nullptr;
    QSpinBox* m_syncTimeout = nullptr;
    QLineEdit* m_webdavUrl = nullptr;
    QLineEdit* m_webdavUser = nullptr;
    QLineEdit* m_webdavPass = nullptr;
    QLineEdit* m_webdavToken = nullptr;
    QCheckBox* m_webdavIgnoreSsl = nullptr;
    QLineEdit* m_s3Endpoint = nullptr;
    QLineEdit* m_s3Region = nullptr;
    QLineEdit* m_s3Bucket = nullptr;
    QLineEdit* m_s3AccessKey = nullptr;
    QLineEdit* m_s3SecretKey = nullptr;
    QLineEdit* m_s3SessionToken = nullptr;
    QLineEdit* m_s3Prefix = nullptr;
    QCheckBox* m_s3PathStyle = nullptr;
    QCheckBox* m_s3IgnoreSsl = nullptr;

    // 协作
    QCheckBox* m_collabEnabled = nullptr;
    QLineEdit* m_collabUrl = nullptr;
    QLineEdit* m_collabToken = nullptr;
    QLineEdit* m_collabUserId = nullptr;
    QLineEdit* m_collabDisplayName = nullptr;
    QLineEdit* m_collabColor = nullptr;
    QSpinBox* m_collabPoll = nullptr;
    QCheckBox* m_collabIgnoreSsl = nullptr;
    QCheckBox* m_collabRealtime = nullptr;   // v5.0 WebSocket 实时协作

    // 更新
    QCheckBox* m_autoUpdate = nullptr;
    QLineEdit* m_updateManifestUrl = nullptr;
    QSpinBox* m_updateCheckHours = nullptr;

    QDialogButtonBox* m_buttonBox = nullptr;
};

} // namespace paper
