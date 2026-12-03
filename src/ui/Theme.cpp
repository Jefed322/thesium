#include "Theme.h"

#include <QApplication>
#include <QFile>
#include <QFont>
#include <QPalette>

namespace paper {
namespace theme {

QString stylesheet() {
    QFile f(QStringLiteral(":/styles/theme.qss"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll());
}

void apply(QApplication* app) {
    if (!app) return;

    // 1) 跨端字体栈：10pt UI 基线（系统默认 9pt 对学术写作偏小）
    QFont uiFont;
    uiFont.setFamilies(UiFonts);
    uiFont.setPointSize(10);
    app->setFont(uiFont);

    // 2) Palette 兜底：自绘控件与未命中 QSS 的控件得到一致的语义色
    QPalette pal = app->palette();
    pal.setColor(QPalette::Window, QColor(color::Surface));
    pal.setColor(QPalette::WindowText, QColor(color::TextPrimary));
    pal.setColor(QPalette::Base, QColor(color::Canvas));
    pal.setColor(QPalette::Text, QColor(color::TextPrimary));
    pal.setColor(QPalette::AlternateBase, QColor(color::Surface2));
    pal.setColor(QPalette::Button, QColor(color::Surface));
    pal.setColor(QPalette::ButtonText, QColor(color::TextPrimary));
    pal.setColor(QPalette::Highlight, QColor(color::Accent));
    pal.setColor(QPalette::HighlightedText, QColor(color::Canvas));
    pal.setColor(QPalette::ToolTipBase, QColor(color::TextPrimary));
    pal.setColor(QPalette::ToolTipText, QColor(color::Canvas));
    pal.setColor(QPalette::PlaceholderText, QColor(color::TextSecondary));
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(color::TextMuted));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(color::TextMuted));
    app->setPalette(pal);

    // 3) 内嵌 QSS：控件 6 态外观
    const QString qss = stylesheet();
    if (!qss.isEmpty()) app->setStyleSheet(qss);
}

} // namespace theme
} // namespace paper
