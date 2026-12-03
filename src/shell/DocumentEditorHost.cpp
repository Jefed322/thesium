#include "DocumentEditorHost.h"

#include "AppSettings.h"
#include "BiProjectionController.h"
#include "DocumentModel.h"
#include "LatexModeShell.h"
#include "PaperPageWidget.h"
#include "SourceEditor.h"
#include "VisualEditor.h"
#include "WordModeShell.h"

#include <QFileInfo>

#include "DocumentSession.h"

#include <QStackedWidget>
#include <QTextCursor>
#include <QVBoxLayout>

namespace paper {

DocumentEditorHost::DocumentEditorHost(DocumentModel* model,
                                       BiProjectionController* controller,
                                       QWidget* parent)
    : QObject(parent), m_model(model), m_controller(controller) {
    build(parent);
}

DocumentEditorHost::DocumentEditorHost(task::DocumentSession* session,
                                       QWidget* parent)
    : QObject(parent), m_session(session) {
    if (session) {
        m_model = session->model();
        m_controller = session->controller();
    }
    build(parent);
}

DocumentEditorHost::~DocumentEditorHost() {
    delete m_latexShell;
    delete m_wordShell;
}

void DocumentEditorHost::build(QWidget* parent) {
    m_root = new QWidget(parent);
    m_root->setObjectName(QStringLiteral("documentEditorHost"));
    auto* layout = new QVBoxLayout(m_root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_shellStack = new QStackedWidget(m_root);
    m_shellStack->setObjectName(QStringLiteral("documentShellStack"));
    layout->addWidget(m_shellStack);

    m_sourceEditor = new SourceEditor();
    m_visualEditor = new VisualEditor();
    if (m_model) {
        m_sourceEditor->setModel(m_model);
        m_visualEditor->setModel(m_model);
    }
    if (m_session && !m_session->path().isEmpty()) {
        m_visualEditor->setResourceDirectory(
            QFileInfo(m_session->path()).absolutePath());
    }

    m_latexShell = new LatexModeShell(m_sourceEditor, m_shellStack);
    m_wordShell = new WordModeShell(m_visualEditor, nullptr, m_shellStack);
    m_shellStack->addWidget(m_latexShell->rootWidget());
    m_shellStack->addWidget(m_wordShell->rootWidget());

    connect(m_sourceEditor, &SourceEditor::sourceChanged,
            this, &DocumentEditorHost::onSourceChanged);
    connect(m_visualEditor, &VisualEditor::viewActivated,
            this, &DocumentEditorHost::viewActivated);
    connect(m_visualEditor, &VisualEditor::sourceEdited,
            this, &DocumentEditorHost::onVisualSourceEdited);
    connect(m_visualEditor, &VisualEditor::nodeSelected,
            this, &DocumentEditorHost::nodeSelected);
    connect(m_visualEditor, &VisualEditor::messageRequested,
            this, &DocumentEditorHost::messageRequested);
    connect(m_visualEditor, &VisualEditor::showInSourceRequested,
            this, &DocumentEditorHost::showInSourceRequested);
    connect(m_visualEditor, &VisualEditor::citationHover,
            this, &DocumentEditorHost::citationHover);
    connect(m_visualEditor, &VisualEditor::citationHoverEnd,
            this, &DocumentEditorHost::citationHoverEnd);
    connect(m_visualEditor, &VisualEditor::editRequested,
            this, &DocumentEditorHost::editRequested);
    connect(m_visualEditor, &VisualEditor::insertRequested,
            this, &DocumentEditorHost::insertRequested);
    connect(m_visualEditor, &VisualEditor::undoRequested,
            this, &DocumentEditorHost::undoRequested);
    connect(m_visualEditor, &VisualEditor::redoRequested,
            this, &DocumentEditorHost::redoRequested);
    connect(m_visualEditor, &VisualEditor::insertTableRequested,
            this, &DocumentEditorHost::insertTableRequested);
    connect(m_visualEditor, &VisualEditor::insertImageRequested,
            this, &DocumentEditorHost::insertImageRequested);
    connect(m_visualEditor, &VisualEditor::insertCitationRequested,
            this, &DocumentEditorHost::insertCitationRequested);

    if (m_controller) {
        connect(m_controller, &BiProjectionController::projectionChanged,
                this, [this](const Projection&) {
                    if (!m_syncing) m_visualEditor->renderProjection();
                });
    }

    m_shellStack->setCurrentIndex(0);
    m_mode = 0;
    m_latexShell->onActivated();
}

void DocumentEditorHost::onSourceChanged(int cursorPos) {
    if (m_syncing || !m_model || !m_controller) return;
    m_syncing = true;
    const QString current = m_sourceEditor->toPlainText();
    if (current != m_model->source()) {
        m_model->replaceAll(current, QStringLiteral("editor-edit"));
    }
    m_controller->onSourceEdited(cursorPos);
    m_visualEditor->renderProjection();
    m_syncing = false;
    Q_EMIT sourceChanged(cursorPos);
}

void DocumentEditorHost::onVisualSourceEdited(int sourcePos) {
    if (m_syncing || !m_model || !m_controller) return;
    m_syncing = true;
    m_sourceEditor->setSourceSilently(m_model->source());
    if (sourcePos >= 0) {
        QTextCursor c = m_sourceEditor->textCursor();
        c.setPosition(qMin(sourcePos, m_model->source().size()));
        m_sourceEditor->setTextCursor(c);
        m_controller->onSourceEdited(sourcePos);
    }
    m_syncing = false;
    Q_EMIT visualSourceEdited(sourcePos);
}

void DocumentEditorHost::setMode(int mode) {
    const int target = qBound(0, mode, 1);
    if (!m_shellStack || target == m_mode) return;

    IUiShell* previous = (m_mode == 0)
        ? static_cast<IUiShell*>(m_latexShell)
        : static_cast<IUiShell*>(m_wordShell);
    IUiShell* next = (target == 0)
        ? static_cast<IUiShell*>(m_latexShell)
        : static_cast<IUiShell*>(m_wordShell);
    if (previous) previous->onDeactivated();
    m_shellStack->setCurrentIndex(target);
    m_mode = target;
    if (next) next->onActivated();
    Q_EMIT modeChanged(target);
}

int DocumentEditorHost::mode() const {
    return m_mode;
}

void DocumentEditorHost::attachRibbon(RibbonBar* ribbon) {
    if (m_wordShell) m_wordShell->attachRibbon(ribbon);
}

void DocumentEditorHost::applyConfig(const AppConfig& config) {
    if (m_visualEditor) {
        m_visualEditor->setParagraphLayout(config.visualFirstLineIndentChars,
                                          config.visualLineHeight,
                                          config.visualParagraphBottomPx);
        m_visualEditor->setSpellCheckEnabled(config.enableSpellCheck);
    }
    if (m_wordShell && m_wordShell->paperPage()) {
        m_wordShell->paperPage()->setContentMargin(qRound(config.pageMarginCm * 38));
    }
    if (m_latexShell) m_latexShell->restoreLayout(config);
    if (m_wordShell) m_wordShell->restoreLayout(config);
}

void DocumentEditorHost::saveLayout(AppConfig& config) const {
    if (m_latexShell) m_latexShell->saveLayout(config);
    if (m_wordShell) m_wordShell->saveLayout(config);
}

} // namespace paper
