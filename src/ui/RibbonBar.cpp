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
    for (QAction* a : actions) {
        const QString text = a->text();
        w += qMax(34, text.size() * 10 + 18);
    }
    for (QComboBox* c : combos) w += c->sizeHint().width() + 4;
    return w + 16;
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
    root->addWidget(m_tabs);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("ribbonPages"));
    root->addWidget(m_pages, 1);

    for (const QString& title : kTabTitles) {
        Page page;
        page.root = new QWidget(m_pages);
        page.root->setObjectName(QStringLiteral("ribbonPage"));
        page.layout = new QHBoxLayout(page.root);
        page.layout->setContentsMargins(8, 6, 8, 4);
        page.layout->setSpacing(6);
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
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    group->rowLayout->addWidget(button);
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

    // 只让靠前的分组保持可见；其余折叠进「更多」菜单。
    int used = 0;
    int foldFrom = page.groups.size();
    for (int i = 0; i < page.groups.size(); ++i) {
        const int w = page.groups.at(i)->preferredWidth();
        if (used + w <= available) used += w;
        else { foldFrom = i; break; }
    }

    for (int i = 0; i < page.groups.size(); ++i) {
        Group* g = page.groups.at(i);
        if (i < foldFrom) {
            g->frame->show();
            continue;
        }
        g->frame->hide();
        if (!g->actions.isEmpty() || !g->combos.isEmpty()) {
            menu->addSection(g->name);
            for (QAction* a : g->actions) menu->addAction(a);
            for (QComboBox* c : g->combos) {
                QMenu* sub = menu->addMenu(c->toolTip().isEmpty() ? c->objectName() : c->toolTip());
                for (int row = 0; row < c->count(); ++row) {
                    QAction* pick = sub->addAction(c->itemText(row));
                    pick->setObjectName(c->objectName() + QStringLiteral("_item"));
                    connect(pick, &QAction::triggered, c, [c, row]() { c->setCurrentIndex(row); });
                }
            }
        }
    }
    page.foldedCount = page.groups.size() - foldFrom;
    page.overflow->setVisible(page.foldedCount > 0);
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
