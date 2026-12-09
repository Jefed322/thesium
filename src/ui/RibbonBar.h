#pragma once

#include <QFrame>
#include <QWidget>

#include <QHash>
#include <QList>
#include <QStringList>

class QAction;
class QComboBox;
class QHBoxLayout;
class QMenu;
class QStackedWidget;
class QTabBar;
class QToolButton;
class QVBoxLayout;

namespace paper {

/**
 * WPS 风格多页签 Ribbon：页签分流 + 分组，窄宽度时把末尾分组折叠到「更多」菜单。
 * 所有动作沿用调用方传入的 objectName，主题与抓帧脚本可直接定位。
 */
class RibbonBar : public QWidget {
    Q_OBJECT
public:
    explicit RibbonBar(QWidget* parent = nullptr);

    /** 页签数量固定为六：开始/插入/页面/引用/审阅/视图。 */
    int tabCount() const;
    QString tabText(int index) const;

    QAction* addAction(int tab, const QString& group, const QString& text,
                       const QString& objectName, bool checkable = false);
    QComboBox* addComboBox(int tab, const QString& group, const QString& objectName,
                           const QStringList& items);

    QAction* action(const QString& objectName) const;
    QComboBox* comboBox(const QString& objectName) const;

    /** 代码模式且对照窗格收起时灰显纯文字格式控件。 */
    void setSourceMode(bool sourceMode);
    void setCurrentTab(int index);
    int currentTab() const;

    QMenu* overflowMenu(int tab) const;
    QToolButton* overflowButton(int tab) const;
    /** 当前被折叠进「更多」菜单的分组数（供布局回归测试）。 */
    int foldedGroupCount(int tab) const;

Q_SIGNALS:
    void currentTabChanged(int index);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Group {
        QString name;
        QFrame* frame = nullptr;
        QHBoxLayout* rowLayout = nullptr;
        QList<QAction*> actions;
        /** 与 actions 一一对应的可视按钮，用于「组内超过上限折叠」时逐个隐藏。 */
        QList<QToolButton*> buttons;
        QList<QComboBox*> combos;
        /** 组内最多直接展示的按钮数，其余进「更多」菜单（P2-11）。 */
        int visibleCap() const { return 6; }
        int visibleButtonCount() const { return qMin(visibleCap(), int(buttons.size())); }
        int preferredWidth() const;
    };
    struct Page {
        QWidget* root = nullptr;
        QHBoxLayout* layout = nullptr;
        QList<Group*> groups;
        QToolButton* overflow = nullptr;
        QMenu* menu = nullptr;
        int foldedCount = 0;
    };

    Group* findGroup(Page& page, const QString& name);
    void relayout(Page& page);
    void relayoutAll();
    void applyFormatEnabled();

    QTabBar* m_tabs = nullptr;
    QStackedWidget* m_pages = nullptr;
    QList<Page> m_tabPages;
    QHash<QString, QAction*> m_actions;
    QHash<QString, QComboBox*> m_combos;
    QHash<QString, int> m_actionTabs;
    bool m_sourceMode = false;
    int m_relayoutDepth = 0;
};

} // namespace paper
