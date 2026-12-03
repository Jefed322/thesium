#pragma once

#include "DocumentModel.h"
#include <QObject>

namespace paper {

enum class EditMode { Source, Visual };

/**
 * 双模式控制器：协调源码视图与可视化视图的切换、光标映射与编辑广播。
 * 不持有数据真相，仅维护"当前光标"与"当前模式"，真相在 DocumentModel。
 */
class BiProjectionController : public QObject {
    Q_OBJECT

public:
    explicit BiProjectionController(DocumentModel* model, QObject* parent = nullptr);

    EditMode mode() const { return m_mode; }

    /** 切到源码模式：保留当前视图光标映射后的源码位置。 */
    int switchToSource(int viewCursorPos);

    /** 切到可视化模式：保留当前源码光标映射后的视图位置。 */
    int switchToVisual(int sourceCursorPos);

    /** 源码视图编辑后调用：同步投影并给出应恢复的视图光标。 */
    int onSourceEdited(int sourcePosAfterEdit);

    /** 可视化视图编辑后调用：同步投影并给出应恢复的源码光标。 */
    int onVisualEdited(int viewPosAfterEdit);

    /** 把源码光标映射到视图光标。 */
    int sourceToView(int sourcePos) const;
    /** 把视图光标映射到源码光标。 */
    int viewToSource(int viewPos) const;

signals:
    void modeChanged(EditMode mode);
    void projectionChanged(const Projection& projection);
    void cursorMovedToSource(int sourcePos);
    void cursorMovedToView(int viewPos);

private:
    DocumentModel* m_model;
    EditMode m_mode = EditMode::Source;
    int m_sourceCursor = 0;
    int m_viewCursor = 0;
};

} // namespace paper
