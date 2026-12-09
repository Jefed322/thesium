#pragma once

#include <QDialog>
#include <QList>

#include "AppSettings.h"
#include "EngineCheck.h"
#include "EngineProfile.h"

class QLabel;
class QProgressDialog;
class QPushButton;
class QTableWidget;

namespace paper {

/**
 * 引擎自检窗口（6.1.4，6.1.5 起按引擎档案检查）。
 *
 * 把 EngineCheck 的逐项结论呈现出来，并提供四类动作：
 *   - 一键修复：创建缓存目录、改用用户目录缓存、关闭「仅本地缓存」；
 *   - 改用本机引擎：检测到本机 TeX Live / MiKTeX 时直接切过去；
 *   - 预下载宏包（仅 Tectonic）：把首次编译的 2.8 GB 下载提前到可控时机；
 *   - 打开引擎设置：需要人工填写路径 / 镜像时跳转。
 */
class EngineCheckDialog : public QDialog {
    Q_OBJECT

public:
    explicit EngineCheckDialog(const AppConfig& config, QWidget* parent = nullptr);

    /** 重新采集并刷新（会阻塞数秒：版本检测 + 网络连接）。 */
    void runCheck();

    /** 编译输出目录，用于检查可写性与磁盘余量（XeLaTeX 档案）。 */
    void setOutputDir(const QString& dir) { m_outputDir = dir; }

    AppConfig config() const { return m_config; }
    bool configModified() const { return m_modified; }
    bool openSettingsRequested() const { return m_openSettingsRequested; }

private:
    void refreshTable(const EngineCheckReport& report);
    void applyFixes();
    void useDetectedEngine();
    void predownloadBundle();
    void detectAlternatives();
    /** 当前档案不是它时，返回第一个可用的备选引擎。 */
    const InstalledEngine* alternativeForCurrent() const;

    AppConfig m_config;
    EngineCheckFacts m_facts;
    QList<InstalledEngine> m_detected;
    QString m_outputDir;
    bool m_detectedOnce = false;
    bool m_modified = false;
    bool m_openSettingsRequested = false;
    bool m_busy = false;

    QLabel* m_headline = nullptr;
    QLabel* m_engineLine = nullptr;
    QLabel* m_statusLine = nullptr;
    QTableWidget* m_table = nullptr;
    QPushButton* m_fixButton = nullptr;
    QPushButton* m_switchButton = nullptr;
    QPushButton* m_downloadButton = nullptr;
};

} // namespace paper
