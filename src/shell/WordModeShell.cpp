#include "WordModeShell.h"

#include "AppSettings.h"
#include "ChapterOutline.h"
#include "FindReplaceBar.h"
#include "PageCanvasHost.h"
#include "PaperPageWidget.h"
#include "RibbonBar.h"

#include "VisualEditor.h"

#include <QAction>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolBar>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

namespace paper {

WordModeShell::WordModeShell(VisualEditor* editor, RibbonBar* ribbon, QWidget* parent)
    : m_editor(editor) {
    m_root = new QWidget(parent);
    m_root->setObjectName(QStringLiteral("wordShell"));
    auto* rootLayout = new QVBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_menuBar = new QMenuBar(m_root);
    m_menuBar->setObjectName(QStringLiteral("wordMenuBar"));
    rootLayout->addWidget(m_menuBar);

    m_toolBar = new QToolBar(m_root);
    m_toolBar->setObjectName(QStringLiteral("wordRibbonToolbar"));
    m_toolBar->setMovable(false);
    m_actPagedCanvas = m_toolBar->addAction(QStringLiteral("分页画布"));
    m_actPagedCanvas->setCheckable(true);
    m_actPagedCanvas->setToolTip(QStringLiteral("按页显示文档（页眉/页脚/页码），编辑仍在连续纸张视图"));
    QObject::connect(m_actPagedCanvas, &QAction::toggled, m_root,
                     [this](bool on) { setPagedCanvasVisible(on); });
    rootLayout->addWidget(m_toolBar);

    // Ribbon 由 MainWindow 持有；多个文档 Shell 切换时挂载到当前壳，避免重复创建。
    m_ribbonHost = new QWidget(m_root);
    m_ribbonHost->setObjectName(QStringLiteral("wordRibbonHost"));
    m_ribbonHostLayout = new QVBoxLayout(m_ribbonHost);
    m_ribbonHostLayout->setContentsMargins(0, 0, 0, 0);
    m_ribbonHostLayout->setSpacing(0);
    rootLayout->addWidget(m_ribbonHost);
    attachRibbon(ribbon);

    m_splitter = new QSplitter(Qt::Horizontal, m_root);
    m_splitter->setObjectName(QStringLiteral("wordShellSplitter"));
    // 6.1.2：导航区限宽且分栏不可折叠，避免纸张区被挤成一条窄缝。
    m_splitter->setChildrenCollapsible(false);

    auto* navHost = new QWidget(m_splitter);
    navHost->setObjectName(QStringLiteral("wordNavigationPane"));
    navHost->setMinimumWidth(180);
    navHost->setMaximumWidth(360);
    auto* navLayout = new QVBoxLayout(navHost);
    navLayout->setContentsMargins(0, 0, 0, 0);
    navLayout->setSpacing(2);
    m_findReplace = new FindReplaceBar(navHost);
    m_findReplace->hide();
    navLayout->addWidget(m_findReplace);

    m_outlineFilter = new QLineEdit(navHost);
    m_outlineFilter->setObjectName(QStringLiteral("outlineFilter"));
    m_outlineFilter->setPlaceholderText(QStringLiteral("过滤导航…"));
    m_outlineFilter->setClearButtonEnabled(true);
    navLayout->addWidget(m_outlineFilter);
    m_outline = new ChapterOutline(navHost);
    navLayout->addWidget(m_outline);
    QObject::connect(m_outlineFilter, &QLineEdit::textChanged,
                     m_outline, &ChapterOutline::setFilter);
    m_splitter->addWidget(navHost);

    m_paperStack = new QStackedWidget(m_splitter);
    m_paperStack->setObjectName(QStringLiteral("wordPaperStack"));

    m_paper = new PaperPageWidget(m_paperStack);
    if (m_editor) {
        m_editor->setParent(m_paper);
        m_paper->setEditor(m_editor);
    }
    auto* paperScroll = new QScrollArea(m_paperStack);
    paperScroll->setObjectName(QStringLiteral("wordPaperScroll"));
    paperScroll->setWidgetResizable(true);
    paperScroll->setFrameShape(QFrame::NoFrame);
    paperScroll->setWidget(m_paper);
    m_paperStack->addWidget(paperScroll);

    m_pageCanvas = new PageCanvasHost(m_paperStack);
    if (m_editor) m_pageCanvas->setDocument(m_editor->document());
    QObject::connect(m_pageCanvas, &PageCanvasHost::pageCountChanged, m_root,
                     [this](int count) {
                         if (m_wordCountLabel && !m_wordCountLabel->text().isEmpty()) {
                             const QString text = m_wordCountLabel->text();
                             const int pos = text.lastIndexOf(QStringLiteral("页 "));
                             if (pos >= 0) {
                                 m_wordCountLabel->setText(
                                     text.left(pos + QStringLiteral("页 ").size())
                                     + QString::number(count));
                             }
                         }
                     });
    m_paperStack->addWidget(m_pageCanvas);

    m_splitter->addWidget(m_paperStack);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_paperStack->setMinimumWidth(420);
    rootLayout->addWidget(m_splitter, 1);

    m_status = new QStatusBar(m_root);
    m_status->setObjectName(QStringLiteral("wordStatusBar"));
    m_nodeHintLabel = new QLabel(m_status);
    m_nodeHintLabel->setObjectName(QStringLiteral("wordNodeHint"));
    m_wordCountLabel = new QLabel(m_status);
    m_wordCountLabel->setObjectName(QStringLiteral("wordWordCount"));
    m_status->addPermanentWidget(m_nodeHintLabel, 1);
    m_status->addPermanentWidget(m_wordCountLabel);
    rootLayout->addWidget(m_status);
}

WordModeShell::~WordModeShell() {
    detachRibbon();
}

void WordModeShell::attachRibbon(RibbonBar* ribbon) {
    if (m_ribbon == ribbon) return;
    detachRibbon();
    if (!ribbon || !m_ribbonHostLayout) return;
    m_ribbon = ribbon;
    m_ribbon->setObjectName(QStringLiteral("wordRibbon"));
    m_ribbonHostLayout->addWidget(m_ribbon);
    m_ribbon->show();
}

void WordModeShell::detachRibbon() {
    if (!m_ribbon) return;
    if (m_ribbonHostLayout) m_ribbonHostLayout->removeWidget(m_ribbon);
    m_ribbon->setParent(nullptr);
    m_ribbon->hide();
    m_ribbon = nullptr;
}

void WordModeShell::setPagedCanvasVisible(bool visible) {
    if (!m_paperStack || !m_pageCanvas) return;
    const int target = visible ? 1 : 0;
    if (m_paperStack->currentIndex() != target) m_paperStack->setCurrentIndex(target);
    if (visible) m_pageCanvas->refresh();
    if (m_actPagedCanvas && m_actPagedCanvas->isChecked() != visible) {
        const QSignalBlocker blocker(m_actPagedCanvas);
        m_actPagedCanvas->setChecked(visible);
    }
}

bool WordModeShell::pagedCanvasVisible() const {
    return m_paperStack && m_paperStack->currentIndex() == 1;
}

void WordModeShell::onActivated() {
    if (m_ribbon) m_ribbon->setSourceMode(false);
}

void WordModeShell::onDeactivated() {}

void WordModeShell::saveLayout(AppConfig& config) const {
    config.wordShellNavRatio = QStringLiteral("%1:%2")
        .arg(m_splitter->sizes().value(0, 180))
        .arg(m_splitter->sizes().value(1, 820));
}

void WordModeShell::restoreLayout(const AppConfig& config) {
    const QStringList parts = config.wordShellNavRatio.split(QLatin1Char(':'));
    if (parts.size() != 2) return;
    bool ok1 = false, ok2 = false;
    const int a = parts.at(0).toInt(&ok1);
    const int b = parts.at(1).toInt(&ok2);
    if (!ok1 || !ok2 || a <= 0 || b <= 0) return;
    m_splitter->setSizes({a, b});

    // 纸张区被压到小于最小宽度时退回默认比例，避免出现 360×1123 的竖条纸。
    const QList<int> sizes = m_splitter->sizes();
    for (int i = 0; i < sizes.size(); ++i) {
        QWidget* w = m_splitter->widget(i);
        if (!w || !w->isVisible()) continue;
        if (sizes.at(i) < w->minimumWidth()) {
            m_splitter->setSizes({260, 900});
            return;
        }
    }
}

void WordModeShell::setStatusText(const QString& text, int timeout) {
    if (m_status) m_status->showMessage(text, timeout);
}

void WordModeShell::setWordCount(int words, int pages) {
    if (!m_wordCountLabel) return;
    m_wordCountLabel->setText(QStringLiteral("字数 %1 · 页 %2").arg(words).arg(pages));
}

void WordModeShell::setNodeHint(const QString& text) {
    if (!m_nodeHintLabel) return;
    m_nodeHintLabel->setText(text);
}

} // namespace paper
