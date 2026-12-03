#pragma once

#include <QString>
#include <QStringList>

class QApplication;

namespace paper {
namespace theme {

/** 在 QApplication 构造后调用一次：设置跨端字体栈、palette，并加载内嵌 QSS。 */
void apply(QApplication* app);

/** 返回内嵌主题样式表（供需要局部套用的组件使用）。 */
QString stylesheet();

/** Design tokens —— QSS 与自绘组件（行号区、芯片、高亮器）共用，避免色值漂移。 */
namespace color {
inline const QString Canvas       = QStringLiteral("#FFFFFF");
inline const QString Surface      = QStringLiteral("#F8FAFC");
inline const QString Surface2     = QStringLiteral("#F1F5F9");
inline const QString Border       = QStringLiteral("#E2E8F0");
inline const QString TextPrimary  = QStringLiteral("#1E293B");
inline const QString TextSecondary= QStringLiteral("#64748B");
inline const QString TextMuted    = QStringLiteral("#94A3B8");
inline const QString Accent       = QStringLiteral("#2563EB");
inline const QString AccentSoft   = QStringLiteral("#EFF6FF");
inline const QString AccentBorder = QStringLiteral("#BFDBFE");
inline const QString Cite         = QStringLiteral("#1D4ED8");
inline const QString Math         = QStringLiteral("#7C3AED");
inline const QString MathSoft     = QStringLiteral("#F5F3FF");
inline const QString Success      = QStringLiteral("#059669");
inline const QString Warning      = QStringLiteral("#D97706");
inline const QString Danger       = QStringLiteral("#DC2626");
inline const QString DangerSoft   = QStringLiteral("#FEE2E2");
inline const QString OpaqueBg     = QStringLiteral("#FEF9C3");
inline const QString OpaqueFg     = QStringLiteral("#854D0E");
} // namespace color

/** 跨端字体栈：UI 字体与等宽字体均带中文回退，避免异机/offscreen 出现方块。 */
inline const QStringList UiFonts = {
    QStringLiteral("Microsoft YaHei UI"), QStringLiteral("PingFang SC"),
    QStringLiteral("Noto Sans CJK SC"), QStringLiteral("sans-serif")
};
inline const QStringList MonoFonts = {
    QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
    QStringLiteral("Noto Sans Mono CJK SC"), QStringLiteral("Microsoft YaHei UI"),
    QStringLiteral("monospace")
};

} // namespace theme
} // namespace paper
