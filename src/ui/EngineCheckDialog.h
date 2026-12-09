#pragma once

#include <QDialog>

#include "AppSettings.h"
#include "EngineCheck.h"

class QLabel;
class QProgressDialog;
class QPushButton;
class QTableWidget;

namespace paper {

/**
 * 引擎自检窗口（6.1.4）。
 *
 * 把 EngineCheck 的逐项结论呈现出来，并提供三类动作：
 *   - 一键修复：创建缓存目录、改用用户目录缓存、关闭「仅本地缓存」；
 *   - 预下载宏包：跑一篇最小文档，把首次编译的 2.8 GB 下载提前到用户可控的时机；
 *   - 打开引擎设置：需要人工填写路径 / 镜像时跳转。
 */
class EngineCheckDialog : public QDialog {
    Q_OBJECT

public:
    explicit EngineCheckDialog(const AppConfig& config, QWidget* parent = nullptr);

    /** 重新采集并刷新（会阻塞数秒：版本检测 + TCP 连接）。 */
    void runCheck();

    AppConfig config() const { return m_config; }
    bool configModified() const { return m_modified; }
    bool openSettingsRequested() const { return m_openSettingsRequested; }

private:
    void refreshTable(const EngineCheckReport& report);
    void applyFixes();
    void predownloadBundle();

    AppConfig m_config;
    EngineCheckFacts m_facts;
    bool m_modified = false;
    bool m_openSettingsRequested = false;
    bool m_busy = false;

    QLabel* m_headline = nullptr;
    QLabel* m_statusLine = nullptr;
    QTableWidget* m_table = nullptr;
    QPushButton* m_fixButton = nullptr;
    QPushButton* m_downloadButton = nullptr;
};

} // namespace paper
