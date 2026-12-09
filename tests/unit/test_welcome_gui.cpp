// 首启引导页回归（6.1.4）：四选一入口、最近文件、引擎状态。
#include <QtTest>

#include <QCheckBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "WelcomePage.h"
#include "EngineCheckDialog.h"
#include "Theme.h"

class TestWelcomeGui : public QObject {
    Q_OBJECT

private slots:
    void hasFourEntryPoints();
    void emitsNewDocumentOnClick();
    void recentFilesAreListedAndOpenable();
    void engineStatusReflectsReadiness();
    void startupCheckboxEmits();
    void rendersPreviewForManualReview();
    void rendersEngineCheckForManualReview();
};

void TestWelcomeGui::hasFourEntryPoints() {
    paper::WelcomePage page(true);
    QVERIFY(page.findChild<QPushButton*>(QStringLiteral("welcomeNewButton")));
    QVERIFY(page.findChild<QPushButton*>(QStringLiteral("welcomeOpenButton")));
    QVERIFY(page.findChild<QPushButton*>(QStringLiteral("welcomeTemplateButton")));
    QVERIFY(page.findChild<QPushButton*>(QStringLiteral("welcomeSampleButton")));
    QVERIFY(page.findChild<QPushButton*>(QStringLiteral("welcomeEngineCheckButton")));
    auto* checkbox = page.findChild<QCheckBox*>(QStringLiteral("welcomeShowOnStartup"));
    QVERIFY(checkbox);
    QVERIFY(checkbox->isChecked());
}

void TestWelcomeGui::emitsNewDocumentOnClick() {
    paper::WelcomePage page(true);
    QSignalSpy spy(&page, &paper::WelcomePage::newDocumentRequested);
    auto* button = page.findChild<QPushButton*>(QStringLiteral("welcomeNewButton"));
    QVERIFY(button);
    QTest::mouseClick(button, Qt::LeftButton);
    QCOMPARE(spy.count(), 1);
}

void TestWelcomeGui::recentFilesAreListedAndOpenable() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString first = dir.filePath(QStringLiteral("first.tex"));
    const QString second = dir.filePath(QStringLiteral("second.tex"));
    for (const QString& path : {first, second}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("\\section{x}\n");
    }

    paper::WelcomePage page(true);
    page.setRecentFiles({first, second, dir.filePath(QStringLiteral("missing.tex"))});

    auto* list = page.findChild<QListWidget*>(QStringLiteral("welcomeRecentList"));
    QVERIFY(list);
    QVERIFY(list->isVisibleTo(&page));
    QCOMPARE(list->count(), 2);
    QVERIFY(list->item(0)->text().contains(QStringLiteral("first.tex")));

    QSignalSpy spy(&page, &paper::WelcomePage::openRecentRequested);
    const QRect rect = list->visualItemRect(list->item(0));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, rect.center());
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), first);
}

void TestWelcomeGui::engineStatusReflectsReadiness() {
    paper::WelcomePage page(true);
    auto* label = page.findChild<QLabel*>(QStringLiteral("welcomeEngineStatus"));
    QVERIFY(label);

    page.setEngineStatus(false, QStringLiteral("未找到编译引擎"));
    QCOMPARE(label->text(), QStringLiteral("未找到编译引擎"));
    QCOMPARE(label->property("engineReady").toBool(), false);

    page.setEngineStatus(true, QStringLiteral("引擎就绪"));
    QCOMPARE(label->property("engineReady").toBool(), true);
}

void TestWelcomeGui::startupCheckboxEmits() {
    paper::WelcomePage page(true);
    QSignalSpy spy(&page, &paper::WelcomePage::showOnStartupChanged);
    auto* checkbox = page.findChild<QCheckBox*>(QStringLiteral("welcomeShowOnStartup"));
    QVERIFY(checkbox);
    checkbox->setChecked(false);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toBool(), false);
}

void TestWelcomeGui::rendersPreviewForManualReview() {
    // 需要人工看版式时：设 THESIUM_WELCOME_SHOT=路径 再跑本用例。
    const QString out = qEnvironmentVariable("THESIUM_WELCOME_SHOT");
    if (out.isEmpty()) QSKIP("未设置 THESIUM_WELCOME_SHOT，跳过截图");
    paper::theme::apply(qApp);
    paper::WelcomePage page(true);
    page.resize(1200, 820);
    page.show();
    QTest::qWait(200);
    QVERIFY2(page.grab().save(out), qPrintable(out));
}

void TestWelcomeGui::rendersEngineCheckForManualReview() {
    const QString out = qEnvironmentVariable("THESIUM_ENGINE_SHOT");
    if (out.isEmpty()) QSKIP("未设置 THESIUM_ENGINE_SHOT，跳过截图");
    paper::theme::apply(qApp);
    QTemporaryDir cache;
    QVERIFY(cache.isValid());
    paper::AppConfig config;
    config.tectonicPath = QStringLiteral("thesium-missing-engine");
    config.bundleCacheDir = cache.path();
    config.bundleOffline = true;   // 跳过网络检测，截图更快
    paper::EngineCheckDialog dialog(config);
    dialog.resize(860, 560);
    dialog.show();
    QTest::qWait(300);
    QVERIFY2(dialog.grab().save(out), qPrintable(out));
}

QTEST_MAIN(TestWelcomeGui)
#include "test_welcome_gui.moc"
