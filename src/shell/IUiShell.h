#pragma once

#include <QString>

class QWidget;

namespace paper {

struct AppConfig;

/**
 * 一套独立 UI 外壳（v5.3）。
 *
 * 每个 Shell 是一个 QWidget 容器，内部的菜单栏/工具栏/状态栏都是普通子部件，
 * 不占用 QMainWindow::setMenuBar()/setStatusBar() 的所有权。
 * 两套 Shell 常驻内存、切换时不销毁，由 ModeHost 负责整窗替换。
 */
class IUiShell {
public:
    virtual ~IUiShell() = default;

    /** 外壳根部件，交给 QMainWindow::setCentralWidget()。 */
    virtual QWidget* rootWidget() = 0;
    virtual const QWidget* rootWidget() const = 0;

    /** 稳定标识，用于配置与诊断：latex / word。 */
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;

    /** 成为活动外壳 / 退出活动外壳。 */
    virtual void onActivated() {}
    virtual void onDeactivated() {}

    /** 各自的布局记忆，切壳与关闭窗口时调用。 */
    virtual void saveLayout(AppConfig& config) const { Q_UNUSED(config); }
    virtual void restoreLayout(const AppConfig& config) { Q_UNUSED(config); }
};

} // namespace paper
