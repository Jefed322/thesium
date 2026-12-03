#include "PaperPageWidget.h"

#include "VisualEditor.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QScrollArea>
#include <QTextDocument>
#include <QVBoxLayout>

namespace paper {

namespace {

/** A4 纸张顶部厘米刻度尺（96DPI 下 1cm≈38px），带左右页边距标识。 */
class PaperRulerWidget : public QWidget {
    Q_OBJECT
public:
    explicit PaperRulerWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("paperRuler"));
        setFixedHeight(22);
    }
    void setMarginPixels(int margin) { m_margin = qMax(0, margin); update(); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int h = height();
        const int cm = 38;  // 96 DPI
        p.fillRect(rect(), QColor(QStringLiteral("#F8FAFD")));
        p.setPen(QColor(QStringLiteral("#94A3B8")));
        p.drawLine(0, h - 1, width(), h - 1);
        for (int x = 0; x <= width(); x += cm) {
            const bool major = (x / cm) % 5 == 0;
            p.drawLine(x, h - (major ? 12 : 7), x, h - 1);
            if (major && x > 0) p.drawText(x + 2, 11, QString::number(x / cm));
        }
        QColor shade(219, 234, 254, 110);
        p.fillRect(0, 0, qMin(m_margin, width() / 2), h, shade);
        p.fillRect(qMax(0, width() - m_margin), 0, m_margin, h, shade);
        p.setPen(QColor(QStringLiteral("#2563EB")));
        p.drawLine(qMin(m_margin, width() / 2), 0, qMin(m_margin, width() / 2), h);
        p.drawLine(qMax(0, width() - m_margin), 0, qMax(0, width() - m_margin), h);
    }

private:
    int m_margin = 96;
};

} // namespace

PaperPageWidget::PaperPageWidget(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("paperPageWidget"));
    setFrameShape(QFrame::NoFrame);
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(QStringLiteral("#E9EDF4")));
    setPalette(pal);

    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(16, 12, 16, 12);
    outer->setSpacing(0);
    outer->addStretch(1);

    m_paper = new QWidget(this);
    m_paper->setObjectName(QStringLiteral("paperSheet"));
    m_paper->setAutoFillBackground(true);
    QPalette paperPal = m_paper->palette();
    paperPal.setColor(QPalette::Window, Qt::white);
    m_paper->setPalette(paperPal);

    m_paperLayout = new QVBoxLayout(m_paper);
    m_paperLayout->setContentsMargins(0, 0, 0, 0);
    m_paperLayout->setSpacing(0);

    m_ruler = new PaperRulerWidget(m_paper);
    m_ruler->hide();
    m_paperLayout->addWidget(m_ruler);

    outer->addWidget(m_paper);
    outer->addStretch(1);
}

void PaperPageWidget::setEditor(VisualEditor* editor) {
    if (m_editor == editor) return;
    m_editor = editor;
    if (!m_editor) return;

    m_editor->setParent(m_paper);
    m_editor->setObjectName(QStringLiteral("paperEditor"));
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_editor->document()->setDocumentMargin(m_margin);
    m_paperLayout->addWidget(m_editor, 1);
    connect(m_editor, &QTextEdit::textChanged, this, &PaperPageWidget::syncPageSize);
    syncPageSize();
}

void PaperPageWidget::syncPageSize() {
    if (!m_paper) return;
    // A4 在 96DPI 下约 794×1123；内容变长时向下生长，不做真实分页。
    const int minHeight = 1123;
    int wanted = minHeight;
    if (m_editor) {
        wanted = qMax(wanted, qCeil(m_editor->document()->size().height()) + 8);
    }
    const int paperWidth = qMin(794, qMax(360, width() - 72));
    const int paperHeight = qMin(qMax(wanted, 420), 40000);
    if (m_paper->width() != paperWidth || m_paper->height() != paperHeight) {
        m_paper->setFixedSize(paperWidth, paperHeight);
    }
}

void PaperPageWidget::setRulerVisible(bool visible) {
    if (m_ruler) m_ruler->setVisible(visible);
}

void PaperPageWidget::setContentMargin(int marginPx) {
    m_margin = qBound(24, marginPx, 240);
    if (m_editor) m_editor->document()->setDocumentMargin(m_margin);
    if (auto* ruler = qobject_cast<PaperRulerWidget*>(m_ruler)) {
        ruler->setMarginPixels(m_margin);
    }
    syncPageSize();
}

bool PaperPageWidget::rulerVisible() const {
    return m_ruler && !m_ruler->isHidden();
}

void PaperPageWidget::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    syncPageSize();
}

void PaperPageWidget::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);
    if (!m_paper) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    // 三层半透明阴影，模拟 Word 纸张浮起效果（避免 QGraphicsDropShadowEffect 的 DPI 兼容问题）。
    const QRect r = m_paper->geometry();
    for (int i = 3; i >= 1; --i) {
        QColor c(15, 23, 42, 12 + (3 - i) * 6);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRect(r.adjusted(-i, -i, i, i));
    }
}

} // namespace paper

#include "PaperPageWidget.moc"
