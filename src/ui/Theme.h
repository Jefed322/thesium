#pragma once

#include <QString>
#include <QStringList>

class QApplication;

namespace paper {
namespace theme {

/** 界面主题模式；System 在启动时读取系统偏好，并监听 ThemeChange 事件。 */
enum class Mode { Light = 0, Dark = 1, System = 2 };

/** 在 QApplication 构造后调用一次；mode 默认亮色，保持旧调用点兼容。 */
void apply(QApplication* app, Mode mode = Mode::Light);

/** 运行时切换主题（设置页保存后立即生效，无需重启）。 */
void setMode(Mode mode);

/** 当前用户选择 / 当前实际生效的色调。 */
Mode mode();
bool isDark();

/** 返回指定模式的样式表；无参版本返回当前实际模式的样式表。 */
QString stylesheet(Mode mode);
QString stylesheet();

/** 按语义 token 取当前主题色，供自绘组件与内联样式使用。 */
QString tokenColor(const char* token);

/** 将片段样式表里的亮色色值按当前主题重着色（供历史内联样式平滑适配）。 */
QString recolor(const QString& css);

/** Design tokens —— 亮色基准值，保留供兼容；新代码请用 tokenColor()。 */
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
