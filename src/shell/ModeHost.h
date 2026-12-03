#pragma once

#include <QHash>
#include <QObject>

class QMainWindow;

namespace paper {

class IUiShell;

/**
 * 双外壳宿主（v5.3）：注册两套 Shell，整窗替换而不销毁任何一套。
 * 共享文档/编译/文献服务仍在 MainWindow，本类只管 UI 壳的切换与生命周期。
 */
class ModeHost : public QObject {
    Q_OBJECT

public:
    explicit ModeHost(QMainWindow* window, QObject* parent = nullptr);

    void registerShell(int mode, IUiShell* shell);
    IUiShell* shell(int mode) const;
    int currentMode() const { return m_currentMode; }

    /** 切换外壳；mode 未注册或已是当前壳时返回 false / true（无操作）。 */
    bool switchTo(int mode);

signals:
    void modeChanged(int mode, int previousMode);

private:
    QMainWindow* m_window = nullptr;
    QHash<int, IUiShell*> m_shells;
    int m_currentMode = -1;
};

} // namespace paper
