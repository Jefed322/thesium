#include "BiProjectionController.h"

namespace paper {

BiProjectionController::BiProjectionController(DocumentModel* model, QObject* parent)
    : QObject(parent), m_model(model) {}

int BiProjectionController::sourceToView(int sourcePos) const {
    return m_model->sourceMap().sourceCursorToView(sourcePos);
}

int BiProjectionController::viewToSource(int viewPos) const {
    return m_model->sourceMap().viewCursorToSource(viewPos);
}

int BiProjectionController::switchToSource(int viewCursorPos) {
    m_viewCursor = viewCursorPos;
    m_sourceCursor = viewToSource(viewCursorPos);
    m_mode = EditMode::Source;
    emit modeChanged(m_mode);
    emit cursorMovedToSource(m_sourceCursor);
    return m_sourceCursor;
}

int BiProjectionController::switchToVisual(int sourceCursorPos) {
    m_sourceCursor = sourceCursorPos;
    m_viewCursor = sourceToView(sourceCursorPos);
    m_mode = EditMode::Visual;
    emit modeChanged(m_mode);
    emit projectionChanged(m_model->project());
    emit cursorMovedToView(m_viewCursor);
    return m_viewCursor;
}

int BiProjectionController::onSourceEdited(int sourcePosAfterEdit) {
    // DocumentModel::applyEdit 已重建 SourceMap；此处仅重算视图光标
    m_sourceCursor = sourcePosAfterEdit;
    m_viewCursor = sourceToView(sourcePosAfterEdit);
    emit projectionChanged(m_model->project());
    return m_viewCursor;
}

int BiProjectionController::onVisualEdited(int viewPosAfterEdit) {
    m_viewCursor = viewPosAfterEdit;
    m_sourceCursor = viewToSource(viewPosAfterEdit);
    emit projectionChanged(m_model->project());
    emit cursorMovedToSource(m_sourceCursor);
    return m_sourceCursor;
}

} // namespace paper
