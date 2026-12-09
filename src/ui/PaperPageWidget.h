#pragma once

#include <QFrame>

class QCheckBox;
class QLabel;
class QVBoxLayout;

namespace paper {

class VisualEditor;

/**
 * 类 Word 纸张页：灰色工作区上居中一张 A4 白纸，VisualEditor 作为内容嵌入。
 * 只做观感容器，不触碰 QTextDocument 的字符序列与 SourceMap 位置映射。
 */
class PaperPageWidget : public QFrame {
    Q_OBJECT
public:
    explicit PaperPageWidget(QWidget* parent = nullptr);

    void setEditor(VisualEditor* editor);
    VisualEditor* editor() const { return m_editor; }

    int contentMargin() const { return m_margin; }
    /** 设置纸张内容边距（像素），同时更新标尺与文档边距。 */
    void setContentMargin(int marginPx);
    void setRulerVisible(bool visible);
    bool rulerVisible() const;

    /** 当前纸张相对标准 A4 的缩放系数（1.0 = 100%），用于状态栏显示与整页/适宽切换。 */
    double pageScale() const;

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void syncPageSize();

    VisualEditor* m_editor = nullptr;
    QWidget* m_paper = nullptr;
    QWidget* m_ruler = nullptr;
    QVBoxLayout* m_paperLayout = nullptr;
    int m_margin = 96; // 约 2.54cm @96DPI
};

} // namespace paper
