#include "LatexModeShell.h"

#include "AppSettings.h"
#include "ChapterOutline.h"
#include "CompileLogPanel.h"

#include "SourceEditor.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenuBar>
#include <QSplitter>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

namespace paper {

LatexModeShell::LatexModeShell(SourceEditor* editor, QWidget* parent)
    : m_editor(editor) {
    m_root = new QWidget(parent);
    m_root->setObjectName(QStringLiteral("latexShell"));
    auto* rootLayout = new QVBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_menuBar = new QMenuBar(m_root);
    m_menuBar->setObjectName(QStringLiteral("latexMenuBar"));
    rootLayout->addWidget(m_menuBar);

    m_toolBar = new QToolBar(m_root);
    m_toolBar->setObjectName(QStringLiteral("latexToolBar"));
    m_toolBar->setMovable(false);
    rootLayout->addWidget(m_toolBar);

    m_findHost = new QWidget(m_root);
    m_findHost->setObjectName(QStringLiteral("latexFindBar"));
    auto* findLayout = new QHBoxLayout(m_findHost);
    findLayout->setContentsMargins(6, 3, 6, 3);
    m_findBar = new QLineEdit(m_findHost);
    m_findBar->setObjectName(QStringLiteral("findInput"));
    m_findBar->setPlaceholderText(QStringLiteral("查找（Ctrl+F，回车下一个）"));
    m_findBar->setClearButtonEnabled(true);
    findLayout->addWidget(m_findBar);
    m_findHost->hide();
    rootLayout->addWidget(m_findHost);

    m_outerSplitter = new QSplitter(Qt::Horizontal, m_root);
    m_outerSplitter->setObjectName(QStringLiteral("latexOutlineSplitter"));
    // 6.1.2：分栏不可折叠、最小段宽受保护，避免编辑器退化到 62 px 这种不可用宽度。
    m_outerSplitter->setChildrenCollapsible(false);
    auto* navHost = new QWidget(m_outerSplitter);
    navHost->setObjectName(QStringLiteral("latexOutlinePane"));
    navHost->setMinimumWidth(180);
    navHost->setMaximumWidth(380);
    auto* navLayout = new QVBoxLayout(navHost);
    navLayout->setContentsMargins(0, 0, 0, 0);
    navLayout->setSpacing(2);
    m_outlineFilter = new QLineEdit(navHost);
    m_outlineFilter->setObjectName(QStringLiteral("outlineFilter"));
    m_outlineFilter->setPlaceholderText(QStringLiteral("过滤导航：标题 / 引用 / 图表 / 标签…"));
    m_outlineFilter->setClearButtonEnabled(true);
    navLayout->addWidget(m_outlineFilter);
    m_outline = new ChapterOutline(navHost);
    navLayout->addWidget(m_outline);
    QObject::connect(m_outlineFilter, &QLineEdit::textChanged,
                     m_outline, &ChapterOutline::setFilter);
    m_outerSplitter->addWidget(navHost);

    m_editSplitter = new QSplitter(Qt::Vertical, m_outerSplitter);
    m_editSplitter->setObjectName(QStringLiteral("latexEditorLogSplitter"));
    m_paneSplitter = new QSplitter(Qt::Horizontal, m_editSplitter);
    m_paneSplitter->setObjectName(QStringLiteral("latexSourcePdfSplitter"));
    m_paneSplitter->setChildrenCollapsible(false);
    if (m_editor) {
        // 编辑器是主工作区：给它一个硬下限，其它面板只能是「余数」而不是它。
        m_editor->setMinimumWidth(420);
        m_editor->setParent(m_paneSplitter);
        m_paneSplitter->addWidget(m_editor);
    }
    m_editSplitter->addWidget(m_paneSplitter);
    m_log = new CompileLogPanel(m_editSplitter);
    m_editSplitter->addWidget(m_log);
    m_editSplitter->setStretchFactor(0, 1);
    m_editSplitter->setStretchFactor(1, 0);
    m_outerSplitter->addWidget(m_editSplitter);
    m_outerSplitter->setStretchFactor(0, 0);
    m_outerSplitter->setStretchFactor(1, 1);
    rootLayout->addWidget(m_outerSplitter, 1);

    m_status = new QStatusBar(m_root);
    m_status->setObjectName(QStringLiteral("latexStatusBar"));
    rootLayout->addWidget(m_status);
}

void LatexModeShell::setPdfPane(QWidget* pdfPane) {
    if (!m_paneSplitter) return;
    if (m_pdfPane == pdfPane && pdfPane && pdfPane->parentWidget() == m_paneSplitter) return;
    m_pdfPane = pdfPane;
    if (pdfPane) {
        pdfPane->setParent(m_paneSplitter);
        m_paneSplitter->addWidget(pdfPane);
        pdfPane->show();
    }
}

void LatexModeShell::onActivated() {}
void LatexModeShell::onDeactivated() {}

void LatexModeShell::saveLayout(AppConfig& config) const {
    config.latexShellSplitRatio = QStringLiteral("%1:%2")
        .arg(m_outerSplitter->sizes().value(0, 220))
        .arg(m_outerSplitter->sizes().value(1, 780));
    config.latexEditorLogRatio = QStringLiteral("%1:%2")
        .arg(m_editSplitter->sizes().value(0, 720))
        .arg(m_editSplitter->sizes().value(1, 280));
    if (m_paneSplitter && m_pdfPane && m_pdfPane->parentWidget() == m_paneSplitter) {
        config.latexTriPaneRatio = QStringLiteral("%1:%2")
            .arg(m_paneSplitter->sizes().value(0, 5000))
            .arg(m_paneSplitter->sizes().value(1, 5000));
    }
}

void LatexModeShell::restoreLayout(const AppConfig& config) {
    // fallback 是「无论如何都可用」的默认比例：恢复出来的尺寸若把某个面板压到
    // 低于它自己的最小宽度（例如从排版模式继承了极窄的大纲），就退回默认值。
    auto apply = [](QSplitter* splitter, const QString& ratio, const QList<int>& fallback) {
        const QStringList parts = ratio.split(QLatin1Char(':'));
        if (parts.size() != 2) return;
        bool ok1 = false, ok2 = false;
        const int a = parts.at(0).toInt(&ok1);
        const int b = parts.at(1).toInt(&ok2);
        if (!ok1 || !ok2 || a <= 0 || b <= 0) return;
        splitter->setSizes({a, b});

        const QList<int> sizes = splitter->sizes();
        for (int i = 0; i < sizes.size(); ++i) {
            QWidget* w = splitter->widget(i);
            if (!w || !w->isVisible()) continue;
            if (sizes.at(i) < w->minimumWidth()) {
                splitter->setSizes(fallback);
                return;
            }
        }
    };
    apply(m_outerSplitter, config.latexShellSplitRatio, {240, 900});
    apply(m_editSplitter, config.latexEditorLogRatio, {720, 280});
    if (m_paneSplitter && m_pdfPane && m_pdfPane->parentWidget() == m_paneSplitter) {
        apply(m_paneSplitter, config.latexTriPaneRatio, {5000, 5000});
    }
}

void LatexModeShell::setStatusText(const QString& text, int timeout) {
    if (m_status) m_status->showMessage(text, timeout);
}

void LatexModeShell::setFindBarVisible(bool visible) {
    if (m_findHost) m_findHost->setVisible(visible);
    if (visible && m_findBar) {
        m_findBar->setFocus();
        m_findBar->selectAll();
    }
}

bool LatexModeShell::findBarVisible() const {
    return m_findHost && m_findHost->isVisible();
}

} // namespace paper
