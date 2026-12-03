#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QSplitter>
#include <QTemporaryDir>
#include <QWidget>

#include "AppSettings.h"

class TestLayout : public QObject {
    Q_OBJECT

private slots:
    void appConfigLayoutRoundtrip();
    void legacyViewModeMigratesToSourceMode();
    void splitterHideShowRestoresSizes();
};

void TestLayout::appConfigLayoutRoundtrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ini = QDir(dir.path()).absoluteFilePath(QStringLiteral("settings.ini"));
    QSettings settings(ini, QSettings::IniFormat);

    paper::AppConfig config = paper::AppConfig::defaults();
    QCOMPARE(config.editorSplitRatio, QStringLiteral("5000:5000"));
    QCOMPARE(config.viewMode, 0);
    QVERIFY(!config.comparePaneCollapsed);

    config.editorSplitRatio = QStringLiteral("6200:3800");
    config.viewMode = 1;
    config.comparePaneCollapsed = true;
    config.sideDockWidth = 520;
    config.saveTo(settings);

    const paper::AppConfig loaded = paper::AppConfig::loadFrom(settings);
    QCOMPARE(loaded.editorSplitRatio, QStringLiteral("6200:3800"));
    QCOMPARE(loaded.viewMode, 1);
    QVERIFY(loaded.comparePaneCollapsed);
    QCOMPARE(loaded.sideDockWidth, 520);

    // 只写业务配置时，布局字段仍从已有键读回（不被默认值覆盖）。
    config.editorSplitRatio = QStringLiteral("7000:3000");
    config.saveTo(settings);
    QCOMPARE(paper::AppConfig::loadFrom(settings).editorSplitRatio,
             QStringLiteral("7000:3000"));
}

void TestLayout::legacyViewModeMigratesToSourceMode() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ini = QDir(dir.path()).absoluteFilePath(QStringLiteral("legacy.ini"));
    QSettings settings(ini, QSettings::IniFormat);
    settings.setValue(QStringLiteral("layout/viewMode"), 2);
    settings.setValue(QStringLiteral("layout/editorSplitRatio"), QStringLiteral("6400:3600"));
    settings.sync();
    paper::AppConfig migrated = paper::AppConfig::loadFrom(settings);
    QCOMPARE(migrated.viewMode, 0);
    QCOMPARE(migrated.editorSplitRatio, QStringLiteral("6400:3600"));

    settings.setValue(QStringLiteral("layout/viewMode"), 7);
    settings.sync();
    QCOMPARE(paper::AppConfig::loadFrom(settings).viewMode, 0);

    settings.setValue(QStringLiteral("layout/viewMode"), 1);
    settings.sync();
    QCOMPARE(paper::AppConfig::loadFrom(settings).viewMode, 1);
}

void TestLayout::splitterHideShowRestoresSizes() {
    QSplitter splitter(Qt::Vertical);
    QWidget* top = new QWidget(&splitter);
    QWidget* bottom = new QWidget(&splitter);
    splitter.addWidget(top);
    splitter.addWidget(bottom);
    splitter.resize(1000, 1000);
    splitter.show();
    splitter.setSizes({600, 400});
    QApplication::processEvents();
    const QList<int> saved = splitter.sizes();
    QVERIFY(saved.size() == 2);
    QVERIFY(saved.at(0) > saved.at(1));

    // 独占模式用 hide/show，隐藏后 sizes 会被 Qt 改写。
    bottom->hide();
    QApplication::processEvents();
    QVERIFY(bottom->isHidden());

    // 切回对照时重新显示并恢复缓存比例。
    bottom->show();
    QApplication::processEvents();
    splitter.setSizes(saved);
    QApplication::processEvents();
    const QList<int> restored = splitter.sizes();
    QCOMPARE(restored.size(), 2);
    QVERIFY(qAbs(restored.at(0) - saved.at(0)) <= 2);
    QVERIFY(qAbs(restored.at(1) - saved.at(1)) <= 2);
}

QTEST_MAIN(TestLayout)
#include "test_layout.moc"
