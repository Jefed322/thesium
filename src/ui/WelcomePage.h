#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace paper {

/**
 * 首启引导页（6.1.4）。
 *
 * 替代「启动即自动载入示例文档」的旧行为：新用户第一眼看到的是四选一
 * （新建 / 打开 / 模板 / 示例）+ 最近文件 + 引擎状态，而不是一篇不知道能不能删的演示稿。
 * 本类只负责界面与信号，打开/新建等动作由 MainWindow 执行。
 */
class WelcomePage : public QWidget {
    Q_OBJECT

public:
    explicit WelcomePage(bool showOnStartup, QWidget* parent = nullptr);

    void setRecentFiles(const QStringList& paths);
    void setEngineStatus(bool ready, const QString& text);

signals:
    void newDocumentRequested();
    void openFileRequested();
    void newFromTemplateRequested();
    void openSampleRequested();
    void openRecentRequested(const QString& path);
    void engineCheckRequested();
    void showOnStartupChanged(bool show);

private:
    QPushButton* createCard(const QString& objectName, const QString& title,
                            const QString& description, const QString& hint);
    QLabel* createLabel(const QString& objectName, const QString& text);

    QListWidget* m_recentList = nullptr;
    QLabel* m_recentEmpty = nullptr;
    QLabel* m_engineLabel = nullptr;
    QPushButton* m_engineButton = nullptr;
    QCheckBox* m_showOnStartup = nullptr;
};

} // namespace paper
