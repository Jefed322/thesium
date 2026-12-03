#include "ModeHost.h"

#include "IUiShell.h"

#include <QMainWindow>
#include <QWidget>

namespace paper {

ModeHost::ModeHost(QMainWindow* window, QObject* parent)
    : QObject(parent), m_window(window) {}

void ModeHost::registerShell(int mode, IUiShell* shell) {
    if (!shell || !shell->rootWidget()) return;
    m_shells.insert(mode, shell);
    // 未激活的外壳挂到主窗口下但隐藏，避免成为顶层窗口。
    shell->rootWidget()->setParent(m_window);
    shell->rootWidget()->hide();
}

IUiShell* ModeHost::shell(int mode) const {
    return m_shells.value(mode, nullptr);
}

bool ModeHost::switchTo(int mode) {
    IUiShell* next = m_shells.value(mode, nullptr);
    if (!next || !m_window) return false;
    const bool alreadyCentral =
        mode == m_currentMode && m_window->centralWidget() == next->rootWidget();
    if (alreadyCentral) return true;

    IUiShell* previousShell = m_shells.value(m_currentMode, nullptr);
    if (previousShell && previousShell != next) previousShell->onDeactivated();

    const int previousMode = m_currentMode;
    // takeCentralWidget 交出所有权且不销毁；随后重新 setParent 保留旧壳。
    QWidget* oldCentral = m_window->takeCentralWidget();
    if (oldCentral) {
        oldCentral->setParent(m_window);
        oldCentral->hide();
    }

    QWidget* nextRoot = next->rootWidget();
    nextRoot->setParent(m_window);
    m_window->setCentralWidget(nextRoot);
    nextRoot->show();

    m_currentMode = mode;
    next->onActivated();
    emit modeChanged(mode, previousMode);
    return true;
}

} // namespace paper
