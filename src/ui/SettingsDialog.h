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

/** 设置页：常规 / 同步后端 / 协作 / 自动更新。 */
class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const AppConfig& config, QWidget* parent = nullptr);

    AppConfig config() const;

private Q_SLOTS:
    void browseTectonic();
    void browsePandoc();
    void browseLibrary();
    void browseSyncRoot();
    void onSyncBackendChanged(int index);
    void restoreDefaults();

private:
    QWidget* createGeneralTab(const AppConfig& config);
    QWidget* createSyncTab(const AppConfig& config);
    QWidget* createCollaborationTab(const AppConfig& config);
    QWidget* createUpdateTab(const AppConfig& config);

    QTabWidget* m_tabs = nullptr;

    // 常规
    QLineEdit* m_tectonicEdit = nullptr;
    QLineEdit* m_pandocEdit = nullptr;
    QLineEdit* m_libraryEdit = nullptr;
    QComboBox* m_libraryScope = nullptr;
    QCheckBox* m_autoSave = nullptr;
    QSpinBox* m_autoSaveInterval = nullptr;
    QSpinBox* m_cacheTtl = nullptr;
    QSpinBox* m_compileTimeout = nullptr;
    QCheckBox* m_sources[4] = {};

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
