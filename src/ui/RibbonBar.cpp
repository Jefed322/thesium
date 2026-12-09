#include "RibbonBar.h"

#include <QAction>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QStackedWidget>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace paper {

namespace {
const QStringList kTabTitles = {
    QStringLiteral("开始"), QStringLiteral("插入"), QStringLiteral("页面"),
    QStringLiteral("引用"), QStringLiteral("审阅"), QStringLiteral("视图")
};
} // namespace

int RibbonBar::Group::preferredWidth() const {
    int w = 0;
    // 只按可直接展示的按钮算宽度：超出的按钮走「更多」菜单，不占横向空间。
    const int shown = visibleButtonCount();
    for (int i = 0; i < shown; ++i) {
        const QString text = actions.at(i)->text();
        w += qMax(52, qMax(34, text.size() * 11 + 22));
    }
    if (buttons.size() > shown) w += 12; // 被折叠的按钮不占宽度，只留一点呼吸空间
    for (QComboBox* c : combos) w += c->sizeHint().width() + 4;
    return w + 18;
}

RibbonBar::RibbonBar(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ribbonBar"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 2);
    root->setSpacing(0);

    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("ribbonTabs"));
    m_tabs->setShape(QTabBar::RoundedNorth);
    m_tabs->setExpanding(false);
    m_tabs->setDocumentMode(true);
    m_tabs->setFixedHeight(32);
    root->addWidget(m_tabs);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("ribbonPages"));
    // P2-11：原内容区只有 64px，按钮被压到 22px 高、文字截断。
    // 这里给出 96px 的内容区，配合 30px 的按钮与分组说明，接近 Word 的密度。
    m_pages->setMinimumHeight(96);
    root->addWidget(m_pages, 1);

    for (const QString& title : kTabTitles) {
        Page page;
        page.root = new QWidget(m_pages);
        page.root->setObjectName(QStringLiteral("ribbonPage"));
        page.layout = new QHBoxLayout(page.root);
        page.layout->setContentsMargins(10, 8, 10, 6);
        page.layout->setSpacing(8);
        page.layout->addStretch(1);

        page.overflow = new QToolButton(page.root);
        page.overflow->setObjectName(QStringLiteral("ribbonOverflow"));
        page.overflow->setText(QStringLiteral("更多 ▾"));
        page.overflow->setToolButtonStyle(Qt::ToolButtonTextOnly);
        page.overflow->setPopupMode(QToolButton::InstantPopup);
        page.menu = new QMenu(page.overflow);
        page.menu->setObjectName(QStringLiteral("ribbonOverflowMenu"));
        page.overflow->setMenu(page.menu);
        page.overflow->hide();
        page.layout->addWidget(page.overflow);

        m_pages->addWidget(page.root);
        m_tabPages.append(page);
        m_tabs->addTab(title);
    }

    connect(m_tabs, &QTabBar::currentChanged,
            this, [this](int index) {
                m_pages->setCurrentIndex(index);
                Q_EMIT currentTabChanged(index);
            });
    setCurrentTab(0);
}

int RibbonBar::tabCount() const { return m_tabs->count(); }

QString RibbonBar::tabText(int index) const { return m_tabs->tabText(index); }

RibbonBar::Group* RibbonBar::findGroup(Page& page, const QString& name) {
    for (Group* g : page.groups) {
        if (g->name == name) return g;
    }
    auto* g = new Group;
    g->name = name;
    g->frame = new QFrame(page.root);
    g->frame->setObjectName(QStringLiteral("ribbonGroup"));
    g->frame->setFrameShape(QFrame::NoFrame);
    auto* frameLayout = new QVBoxLayout(g->frame);
    frameLayout->setContentsMargins(6, 2, 6, 2);
    frameLayout->setSpacing(2);

    auto* row = new QWidget(g->frame);
    row->setObjectName(QStringLiteral("ribbonGroupRow"));
    g->rowLayout = new QHBoxLayout(row);
    g->rowLayout->setContentsMargins(0, 0, 0, 0);
    g->rowLayout->setSpacing(3);
    frameLayout->addWidget(row, 1);

    auto* caption = new QLabel(name, g->frame);
    caption->setObjectName(QStringLiteral("ribbonGroupCaption"));
    caption->setAlignment(Qt::AlignHCenter);
    frameLayout->addWidget(caption);

    // 插到 overflow 按钮之前。
    page.layout->insertWidget(page.layout->count() - 2, g->frame);
    page.groups.append(g);
    return g;
}

QAction* RibbonBar::addAction(int tab, const QString& groupName, const QString& text,
                              const QString& objectName, bool checkable) {
    if (tab < 0 || tab >= m_tabPages.size()) return nullptr;
    Page& page = m_tabPages[tab];
    Group* group = findGroup(page, groupName);
    auto* a = new QAction(text, this);
    a->setObjectName(objectName);
    a->setCheckable(checkable);
    auto* button = new QToolButton(group->frame);
    button->setObjectName(objectName);
    button->setDefaultAction(a);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    // P2-11：按钮至少 30px 高，并且不再被压到只显示省略号。
    button->setMinimumHeight(30);
    button->setMinimumWidth(52);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    group->rowLayout->addWidget(button);
    group->buttons.append(button);
    group->actions.append(a);
    m_actions.insert(objectName, a);
    m_actionTabs.insert(objectName, tab);
    return a;
}

QComboBox* RibbonBar::addComboBox(int tab, const QString& groupName,
                                  const QString& objectName, const QStringList& items) {
    if (tab < 0 || tab >= m_tabPages.size()) return nullptr;
    Page& page = m_tabPages[tab];
    Group* group = findGroup(page, groupName);
    auto* combo = new QComboBox(group->frame);
    combo->setObjectName(objectName);
    combo->addItems(items);
    group->rowLayout->addWidget(combo);
    group->combos.append(combo);
    m_combos.insert(objectName, combo);
    return combo;
}

QAction* RibbonBar::action(const QString& objectName) const {
    return m_actions.value(objectName, nullptr);
}

QComboBox* RibbonBar::comboBox(const QString& objectName) const {
    return m_combos.value(objectName, nullptr);
}

void RibbonBar::setSourceMode(bool sourceMode) {
    if (m_sourceMode == sourceMode) return;
    m_sourceMode = sourceMode;
    applyFormatEnabled();
}

void RibbonBar::applyFormatEnabled() {
    for (auto it = m_actions.constBegin(); it != m_actions.constEnd(); ++it) {
        const QString name = it.key();
        const bool isFormat = name.startsWith(QStringLiteral("format"))
                              || name == QStringLiteral("insertTable")
                              || name == QStringLiteral("insertImage");
        if (isFormat) it.value()->setEnabled(!m_sourceMode);
    }
    for (auto it = m_combos.constBegin(); it != m_combos.constEnd(); ++it) {
        if (it.key().startsWith(QStringLiteral("format"))) {
            it.value()->setEnabled(!m_sourceMode);
        }
    }
}

void RibbonBar::setCurrentTab(int index) {
    const int safe = qBound(0, index, qMax(0, m_tabs->count() - 1));
    if (m_tabs->currentIndex() != safe) m_tabs->setCurrentIndex(safe);
    if (m_pages->currentIndex() != safe) m_pages->setCurrentIndex(safe);
}

int RibbonBar::currentTab() const { return m_tabs->currentIndex(); }

QMenu* RibbonBar::overflowMenu(int tab) const {
    return (tab >= 0 && tab < m_tabPages.size()) ? m_tabPages.at(tab).menu : nullptr;
}

QToolButton* RibbonBar::overflowButton(int tab) const {
    return (tab >= 0 && tab < m_tabPages.size()) ? m_tabPages.at(tab).overflow : nullptr;
}

int RibbonBar::foldedGroupCount(int tab) const {
    return (tab >= 0 && tab < m_tabPages.size()) ? m_tabPages.at(tab).foldedCount : 0;
}

void RibbonBar::relayout(Page& page) {
    QMenu* menu = page.menu;
    menu->clear();

    const int available = qMax(width(), qMax(m_pages ? m_pages->width() : 0,
                                             page.root->width())) - 16;
    if (available <= 0) return;

    // 第一轮：只让靠前的分组保持可见；其余整组折叠进「更多」菜单。
    int used = 0;
    int foldFrom = page.groups.size();
    for (int i = 0; i < page.groups.size(); ++i) {
        const int w = page.groups.at(i)->preferredWidth();
        if (used + w <= available) used += w;
        else { foldFrom = i; break; }
    }

    int overflowItems = 0;
    for (int i = 0; i < page.groups.size(); ++i) {
        Group* g = page.groups.at(i);
        if (i >= foldFrom) {
            g->frame->hide();
            if (!g->actions.isEmpty() || !g->combos.isEmpty()) {
                menu->addSection(g->name);
                for (QAction* a : g->actions) {
                    menu->addAction(a);
                    ++overflowItems;
                }
                for (QComboBox* c : g->combos) {
                    QMenu* sub = menu->addMenu(c->toolTip().isEmpty() ? c->objectName()
                                                                      : c->toolTip());
                    for (int row = 0; row < c->count(); ++row) {
                        QAction* pick = sub->addAction(c->itemText(row));
                        pick->setObjectName(c->objectName() + QStringLiteral("_item"));
                        connect(pick, &QAction::triggered, c, [c, row]() {
                            c->setCurrentIndex(row);
                        });
                    }
                    ++overflowItems;
                }
            }
            continue;
        }

        g->frame->show();
        // 第二轮：组内按钮超过上限的部分折叠（P2-11：「段落」组 9 个按钮曾被截断）。
        const int shown = g->visibleButtonCount();
        for (int b = 0; b < g->buttons.size(); ++b) {
            g->buttons.at(b)->setVisible(b < shown);
        }
        if (g->buttons.size() > shown) {
            menu->addSection(QStringLiteral("%1（更多）").arg(g->name));
            for (int b = shown; b < g->actions.size(); ++b) {
                menu->addAction(g->actions.at(b));
                ++overflowItems;
            }
        }
    }
    page.foldedCount = page.groups.size() - foldFrom;
    page.overflow->setVisible(overflowItems > 0);
}

void RibbonBar::relayoutAll() {
    if (m_relayoutDepth > 0) return;
    ++m_relayoutDepth;
    for (Page& page : m_tabPages) relayout(page);
    --m_relayoutDepth;
}

void RibbonBar::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    relayoutAll();
}

} // namespace paper
