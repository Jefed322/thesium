#include "Theme.h"

#include <QApplication>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QPalette>
#include <QRegularExpression>
#include <QStyleHints>

namespace paper {
namespace theme {

void applyPalette(QApplication* app);

namespace {

QApplication* s_app = nullptr;
Mode s_mode = Mode::Light;
bool s_dark = false;

const QHash<QString, QString>& lightTokens() {
    static const QHash<QString, QString> t = {
        {QString::fromUtf8("canvas"), QString::fromUtf8("#FFFFFF")}, {QString::fromUtf8("surface"), QString::fromUtf8("#F8FAFC")}, {QString::fromUtf8("surface2"), QString::fromUtf8("#F1F5F9")},
        {QString::fromUtf8("surfaceHover"), QString::fromUtf8("#E2E8F0")}, {QString::fromUtf8("surfaceStrong"), QString::fromUtf8("#CBD5E1")},
        {QString::fromUtf8("accentSoft"), QString::fromUtf8("#EFF6FF")}, {QString::fromUtf8("accentSoft2"), QString::fromUtf8("#DBEAFE")},
        {QString::fromUtf8("accentSoft3"), QString::fromUtf8("#BFDBFE")}, {QString::fromUtf8("accentSoft4"), QString::fromUtf8("#F5F9FF")},
        {QString::fromUtf8("accentSoft5"), QString::fromUtf8("#93C5FD")}, {QString::fromUtf8("accent"), QString::fromUtf8("#2563EB")},
        {QString::fromUtf8("accentHover"), QString::fromUtf8("#1D4ED8")}, {QString::fromUtf8("accentPressed"), QString::fromUtf8("#1E40AF")},
        {QString::fromUtf8("tooltipBg"), QString::fromUtf8("#1E293B")}, {QString::fromUtf8("tooltipText"), QString::fromUtf8("#FFFFFF")},
        {QString::fromUtf8("scrollHandleHover"), QString::fromUtf8("#94A3B8")},
        {QString::fromUtf8("stagePaper"), QString::fromUtf8("#E8EDF3")}, {QString::fromUtf8("stagePaper2"), QString::fromUtf8("#E9EDF4")},
        {QString::fromUtf8("mathSoft"), QString::fromUtf8("#F5F3FF")}, {QString::fromUtf8("dangerSoft"), QString::fromUtf8("#FEE2E2")}, {QString::fromUtf8("paper"), QString::fromUtf8("#FFFFFF")},
        {QString::fromUtf8("textPrimary"), QString::fromUtf8("#1E293B")}, {QString::fromUtf8("textStrong"), QString::fromUtf8("#0F172A")},
        {QString::fromUtf8("textSecondary"), QString::fromUtf8("#334155")}, {QString::fromUtf8("textSecondaryAlt"), QString::fromUtf8("#475569")},
        {QString::fromUtf8("textMuted"), QString::fromUtf8("#64748B")}, {QString::fromUtf8("textDisabled"), QString::fromUtf8("#94A3B8")},
        {QString::fromUtf8("accentText"), QString::fromUtf8("#1D4ED8")}, {QString::fromUtf8("accentTextBright"), QString::fromUtf8("#2563EB")},
        {QString::fromUtf8("accentTextPressed"), QString::fromUtf8("#1E40AF")}, {QString::fromUtf8("accentTextSoft"), QString::fromUtf8("#BFDBFE")},
        {QString::fromUtf8("onAccent"), QString::fromUtf8("#FFFFFF")}, {QString::fromUtf8("mathText"), QString::fromUtf8("#6D28D9")},
        {QString::fromUtf8("dangerText"), QString::fromUtf8("#DC2626")}, {QString::fromUtf8("dangerTextStrong"), QString::fromUtf8("#B91C1C")},
        {QString::fromUtf8("warningText"), QString::fromUtf8("#B45309")},
        {QString::fromUtf8("textOnDisabled"), QString::fromUtf8("#CBD5E1")}, {QString::fromUtf8("textOnDisabledAlt"), QString::fromUtf8("#F8FAFC")},
        {QString::fromUtf8("border"), QString::fromUtf8("#E2E8F0")}, {QString::fromUtf8("borderStrong"), QString::fromUtf8("#CBD5E1")},
        {QString::fromUtf8("borderHover"), QString::fromUtf8("#93C5FD")}, {QString::fromUtf8("borderAccent"), QString::fromUtf8("#2563EB")},
        {QString::fromUtf8("borderAccentHover"), QString::fromUtf8("#1D4ED8")}, {QString::fromUtf8("borderAccentPressed"), QString::fromUtf8("#1E40AF")},
        {QString::fromUtf8("borderAccentSoft"), QString::fromUtf8("#BFDBFE")}, {QString::fromUtf8("borderLink"), QString::fromUtf8("#60A5FA")},
        {QString::fromUtf8("borderPaper"), QString::fromUtf8("#D8DEE9")}, {QString::fromUtf8("borderMath"), QString::fromUtf8("#DDD6FE")},
        {QString::fromUtf8("borderDanger"), QString::fromUtf8("#FECACA")}, {QString::fromUtf8("borderDangerStrong"), QString::fromUtf8("#FCA5A5")},
        {QString::fromUtf8("gridline"), QString::fromUtf8("#F1F5F9")},
        {QString::fromUtf8("opaqueBg"), QString::fromUtf8("#FEF9C3")}, {QString::fromUtf8("opaqueFg"), QString::fromUtf8("#854D0E")},
        {QString::fromUtf8("mathTeal"), QString::fromUtf8("#0F766E")},
    };
    return t;
}

const QHash<QString, QString>& darkTokens() {
    static const QHash<QString, QString> t = {
        {QString::fromUtf8("canvas"), QString::fromUtf8("#0B1220")}, {QString::fromUtf8("surface"), QString::fromUtf8("#111C2E")}, {QString::fromUtf8("surface2"), QString::fromUtf8("#1B283D")},
        {QString::fromUtf8("surfaceHover"), QString::fromUtf8("#26364F")}, {QString::fromUtf8("surfaceStrong"), QString::fromUtf8("#33445F")},
        {QString::fromUtf8("accentSoft"), QString::fromUtf8("#132A4A")}, {QString::fromUtf8("accentSoft2"), QString::fromUtf8("#1B3A66")},
        {QString::fromUtf8("accentSoft3"), QString::fromUtf8("#244A7F")}, {QString::fromUtf8("accentSoft4"), QString::fromUtf8("#12243D")},
        {QString::fromUtf8("accentSoft5"), QString::fromUtf8("#2C5282")}, {QString::fromUtf8("accent"), QString::fromUtf8("#2563EB")},
        {QString::fromUtf8("accentHover"), QString::fromUtf8("#3B82F6")}, {QString::fromUtf8("accentPressed"), QString::fromUtf8("#1E40AF")},
        {QString::fromUtf8("tooltipBg"), QString::fromUtf8("#E2E8F0")}, {QString::fromUtf8("tooltipText"), QString::fromUtf8("#0B1220")},
        {QString::fromUtf8("scrollHandleHover"), QString::fromUtf8("#475569")},
        {QString::fromUtf8("stagePaper"), QString::fromUtf8("#070C15")}, {QString::fromUtf8("stagePaper2"), QString::fromUtf8("#070C15")},
        {QString::fromUtf8("mathSoft"), QString::fromUtf8("#241547")}, {QString::fromUtf8("dangerSoft"), QString::fromUtf8("#3B1D22")}, {QString::fromUtf8("paper"), QString::fromUtf8("#E8EDF3")},
        {QString::fromUtf8("textPrimary"), QString::fromUtf8("#E2E8F0")}, {QString::fromUtf8("textStrong"), QString::fromUtf8("#F8FAFC")},
        {QString::fromUtf8("textSecondary"), QString::fromUtf8("#CBD5E1")}, {QString::fromUtf8("textSecondaryAlt"), QString::fromUtf8("#B8C7DB")},
        {QString::fromUtf8("textMuted"), QString::fromUtf8("#94A3B8")}, {QString::fromUtf8("textDisabled"), QString::fromUtf8("#64748B")},
        {QString::fromUtf8("accentText"), QString::fromUtf8("#93C5FD")}, {QString::fromUtf8("accentTextBright"), QString::fromUtf8("#60A5FA")},
        {QString::fromUtf8("accentTextPressed"), QString::fromUtf8("#BFDBFE")}, {QString::fromUtf8("accentTextSoft"), QString::fromUtf8("#BFDBFE")},
        {QString::fromUtf8("onAccent"), QString::fromUtf8("#FFFFFF")}, {QString::fromUtf8("mathText"), QString::fromUtf8("#C4B5FD")},
        {QString::fromUtf8("dangerText"), QString::fromUtf8("#FCA5A5")}, {QString::fromUtf8("dangerTextStrong"), QString::fromUtf8("#F87171")},
        {QString::fromUtf8("warningText"), QString::fromUtf8("#FBBF24")},
        {QString::fromUtf8("textOnDisabled"), QString::fromUtf8("#94A3B8")}, {QString::fromUtf8("textOnDisabledAlt"), QString::fromUtf8("#94A3B8")},
        {QString::fromUtf8("border"), QString::fromUtf8("#334155")}, {QString::fromUtf8("borderStrong"), QString::fromUtf8("#475569")},
        {QString::fromUtf8("borderHover"), QString::fromUtf8("#60A5FA")}, {QString::fromUtf8("borderAccent"), QString::fromUtf8("#3B82F6")},
        {QString::fromUtf8("borderAccentHover"), QString::fromUtf8("#60A5FA")}, {QString::fromUtf8("borderAccentPressed"), QString::fromUtf8("#2563EB")},
        {QString::fromUtf8("borderAccentSoft"), QString::fromUtf8("#1D4ED8")}, {QString::fromUtf8("borderLink"), QString::fromUtf8("#60A5FA")},
        {QString::fromUtf8("borderPaper"), QString::fromUtf8("#334155")}, {QString::fromUtf8("borderMath"), QString::fromUtf8("#6D28D9")},
        {QString::fromUtf8("borderDanger"), QString::fromUtf8("#7F1D1D")}, {QString::fromUtf8("borderDangerStrong"), QString::fromUtf8("#B91C1C")},
        {QString::fromUtf8("gridline"), QString::fromUtf8("#1B283D")},
        {QString::fromUtf8("opaqueBg"), QString::fromUtf8("#3F3510")}, {QString::fromUtf8("opaqueFg"), QString::fromUtf8("#FDE68A")},
        {QString::fromUtf8("mathTeal"), QString::fromUtf8("#5EEAD4")},
    };
    return t;
}

bool systemPrefersDark() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return false;
#endif
}

/** 系统主题变化时刷新（Windows 会发 ThemeChange；其他平台至少启动时正确）。 */
class ThemeWatcher : public QObject {
public:
    bool eventFilter(QObject* object, QEvent* event) override {
        Q_UNUSED(object);
        if (event->type() == QEvent::ThemeChange && s_mode == Mode::System) {
            const bool dark = systemPrefersDark();
            if (dark != s_dark) {
                s_dark = dark;
                if (s_app) {
                    s_app->setStyleSheet(stylesheet());
                    applyPalette(s_app);
                }
            }
        }
        return false;
    }
};

ThemeWatcher* watcher() {
    static ThemeWatcher w;
    return &w;
}

} // namespace

void applyPalette(QApplication* app) {
    if (!app) return;
    QPalette pal = app->palette();
    const auto color = [](const char* token) { return QColor(tokenColor(token)); };
    pal.setColor(QPalette::Window, color("surface"));
    pal.setColor(QPalette::WindowText, color("textPrimary"));
    pal.setColor(QPalette::Base, color("canvas"));
    pal.setColor(QPalette::Text, color("textPrimary"));
    pal.setColor(QPalette::AlternateBase, color("surface2"));
    pal.setColor(QPalette::Button, color("surface"));
    pal.setColor(QPalette::ButtonText, color("textPrimary"));
    pal.setColor(QPalette::Highlight, color("accent"));
    pal.setColor(QPalette::HighlightedText, color("onAccent"));
    pal.setColor(QPalette::ToolTipBase, color("tooltipBg"));
    pal.setColor(QPalette::ToolTipText, color("tooltipText"));
    pal.setColor(QPalette::PlaceholderText, color("textMuted"));
    pal.setColor(QPalette::Disabled, QPalette::Text, color("textDisabled"));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, color("textDisabled"));
    app->setPalette(pal);
}

QString stylesheet(Mode mode) {
    QFile f(QStringLiteral(":/styles/theme.qss"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    const QString source = QString::fromUtf8(f.readAll());
    const QHash<QString, QString>& tokens =
        (mode == Mode::Dark || (mode == Mode::System && systemPrefersDark()))
            ? darkTokens() : lightTokens();
    static const QRegularExpression pattern(QStringLiteral("\\{\\{(\\w+)\\}\\}"));
    auto it = pattern.globalMatch(source);
    QString out;
    out.reserve(source.size());
    int last = 0;
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out.append(source.mid(last, m.capturedStart() - last));
        out.append(tokens.value(m.captured(1), m.captured(0)));
        last = m.capturedEnd();
    }
    out.append(source.mid(last));
    return out;
}

QString stylesheet() {
    return stylesheet(s_mode);
}

QString tokenColor(const char* token) {
    const QHash<QString, QString>& tokens = s_dark ? darkTokens() : lightTokens();
    return tokens.value(QString::fromLatin1(token), QStringLiteral("#000000"));
}

QString recolor(const QString& css) {
    if (!s_dark) return css;
    const QHash<QString, QString>& light = lightTokens();
    const QHash<QString, QString>& dark = darkTokens();
    // 亮色色值 → token 的反查表（含历史上出现过但不在 token 表中的色值）
    static QHash<QString, QString> reverse;
    if (reverse.isEmpty()) {
        for (auto it = light.cbegin(); it != light.cend(); ++it)
            reverse.insert(it.value().toLower(), it.key());
        reverse.insert(QStringLiteral("#b91c1c"), QStringLiteral("dangerTextStrong"));
        reverse.insert(QStringLiteral("#475569"), QStringLiteral("textSecondaryAlt"));
        reverse.insert(QStringLiteral("#0f172a"), QStringLiteral("textStrong"));
        reverse.insert(QStringLiteral("#334155"), QStringLiteral("textSecondary"));
        reverse.insert(QStringLiteral("#ffffff"), QStringLiteral("canvas"));
        reverse.insert(QStringLiteral("#64748b"), QStringLiteral("textMuted"));
        reverse.insert(QStringLiteral("#2563eb"), QStringLiteral("accentTextBright"));
        reverse.insert(QStringLiteral("#dbeafe"), QStringLiteral("accentSoft2"));
    }
    QString out = css;
    static const QRegularExpression hex(QStringLiteral("#[0-9A-Fa-f]{6}\\b"));
    auto it = hex.globalMatch(out);
    int offset = 0;
    QString result;
    result.reserve(out.size());
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        result.append(out.mid(offset, m.capturedStart() - offset));
        const QString token = reverse.value(m.captured().toLower());
        result.append(token.isEmpty() ? m.captured() : dark.value(token, m.captured()));
        offset = m.capturedEnd();
    }
    result.append(out.mid(offset));
    return result;
}

Mode mode() { return s_mode; }

bool isDark() { return s_dark; }

void setMode(Mode mode) {
    if (s_mode == mode && s_app) return;
    s_mode = mode;
    s_dark = (mode == Mode::Dark) || (mode == Mode::System && systemPrefersDark());
    if (!s_app) return;
    s_app->setStyleSheet(stylesheet());
    applyPalette(s_app);
}

void apply(QApplication* app, Mode mode) {
    s_app = app;
    if (!app) return;

    // 跨端字体栈：10pt UI 基线（系统默认 9pt 对学术写作偏小）
    QFont uiFont;
    uiFont.setFamilies(UiFonts);
    uiFont.setPointSize(10);
    app->setFont(uiFont);

    s_mode = mode;
    s_dark = (mode == Mode::Dark) || (mode == Mode::System && systemPrefersDark());
    applyPalette(app);
    const QString qss = stylesheet();
    if (!qss.isEmpty()) app->setStyleSheet(qss);

    if (mode == Mode::System)
        app->installEventFilter(watcher());
}

} // namespace theme
} // namespace paper
