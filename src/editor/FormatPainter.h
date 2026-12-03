#pragma once

#include <QObject>
#include <QTextCharFormat>
#include <QTextBlockFormat>

namespace paper {

/**
 * 格式刷状态机：capture -> arm -> apply(out)。
 * 不持有编辑器指针，apply 只写调用方传入的格式对象，由调用方决定如何落到选区。
 * Esc 对应 cancel()；双击对应 armKeep()，应用后不自动退出待用状态。
 */
class FormatPainter : public QObject {
    Q_OBJECT

public:
    enum class State { Idle, Armed };

    explicit FormatPainter(QObject* parent = nullptr);

    /** 采样源格式，状态回到 Idle（采样本身不代表进入刷格式状态）。 */
    void capture(const QTextCharFormat& charFormat,
                 const QTextBlockFormat& blockFormat);
    /** 进入待应用状态；未采样时无效。 */
    void arm();
    /** 双击式保持：进入待应用状态，且应用后继续保持。 */
    void armKeep();
    /** 若已 Armed 且有采样，写 out 参数并返回 true；默认应用一次即回 Idle。 */
    bool apply(QTextCharFormat& outCharFormat,
               QTextBlockFormat& outBlockFormat);

    void cancel();
    void setKeepAfterApply(bool keep) { m_keepAfterApply = keep; }
    bool keepAfterApply() const { return m_keepAfterApply; }
    State state() const { return m_state; }
    bool hasCapture() const { return m_hasCapture; }
    QTextCharFormat capturedCharFormat() const { return m_charFormat; }
    QTextBlockFormat capturedBlockFormat() const { return m_blockFormat; }

public Q_SLOTS:
    void onEscape() { cancel(); }

Q_SIGNALS:
    void stateChanged(State state);
    void applied();
    void cancelled();

private:
    void setState(State state);

    QTextCharFormat m_charFormat;
    QTextBlockFormat m_blockFormat;
    bool m_hasCapture = false;
    State m_state = State::Idle;
    bool m_keepAfterApply = false;
};

} // namespace paper
