// v6.1.6 亮/暗双主题：token 渲染、运行时切换、配置持久化、片段重着色
#include <QApplication>
#include <QObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "AppSettings.h"
#include "Theme.h"

using namespace paper;

class ThemeModesTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        // 先加载亮色 token 快照作基准
        theme::apply(static_cast<QApplication*>(qApp), theme::Mode::Light);
    }

    void lightAndDarkStylesDiffer() {
        const QString light = theme::stylesheet(theme::Mode::Light);
        const QString dark = theme::stylesheet(theme::Mode::Dark);
        QVERIFY(light.contains(QStringLiteral("#FFFFFF")));
        QVERIFY(dark.contains(QStringLiteral("#0B1220")));
        QVERIFY(light != dark);
        // 不得残留未替换的 token
        QVERIFY(!dark.contains(QStringLiteral("{{")));
        QVERIFY(!light.contains(QStringLiteral("{{")));
    }

    void runtimeSwitchChangesPalette() {
        theme::setMode(theme::Mode::Light);
        QVERIFY(!theme::isDark());
        QCOMPARE(theme::tokenColor("canvas"), QStringLiteral("#FFFFFF"));

        theme::setMode(theme::Mode::Dark);
        QVERIFY(theme::isDark());
        QCOMPARE(theme::tokenColor("canvas"), QStringLiteral("#0B1220"));
        QVERIFY(qApp->palette().window().color() == QColor(QStringLiteral("#111C2E")));

        theme::setMode(theme::Mode::Light);
        QVERIFY(!theme::isDark());
    }

    void recolorOnlyWhenDark() {
        const QString css = QStringLiteral("background:#FFFFFF;color:#1E293B;");
        theme::setMode(theme::Mode::Light);
        QCOMPARE(theme::recolor(css), css);
        theme::setMode(theme::Mode::Dark);
        const QString recolored = theme::recolor(css);
        QVERIFY(recolored.contains(QStringLiteral("#0B1220")));
        QVERIFY(recolored.contains(QStringLiteral("#E2E8F0")));
        theme::setMode(theme::Mode::Light);
    }

    void configRoundTrip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/settings.ini");
        QSettings settings(path, QSettings::IniFormat);

        AppConfig cfg = AppConfig::defaults();
        cfg.themeMode = 1;
        cfg.saveTo(settings);
        settings.sync();

        QCOMPARE(AppConfig::loadFrom(settings).themeMode, 1);
        cfg.themeMode = 2;
        cfg.saveTo(settings);
        settings.sync();
        QCOMPARE(AppConfig::loadFrom(settings).themeMode, 2);
    }

    void cleanupTestCase() {
        theme::setMode(theme::Mode::Light);
    }
};

QTEST_MAIN(ThemeModesTest)
#include "test_theme_modes.moc"
