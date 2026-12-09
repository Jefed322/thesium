// 主窗口菜单结构回归：6.1.2 依据实机体验报告补齐了「新建」「剪贴板」「查找替换」「重置布局」。
#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>

#include "MainWindow.h"

class TestMainWindowMenu : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void fileMenuHasNewAndLifecycle();
    void editMenuHasClipboardAndFind();
    void viewMenuHasLayoutRecovery();
    void windowTitleShowsFullVersion();
    void windowCannotCollapseBelowMinimum();
    void commandLineFileKeepsWindowSize();
    void modeActionsStayInSyncWithShell();
    void compileMenuHasControlActions();
    void viewMenuGroupsPanelActions();
    void helpMenuOpensWelcomePage();
    void welcomePageStartsNewDocument();

private:
    // 测试必须与用户真实配置隔离：真实配置里有上次会话、未保存快照与
    // maximized=true，会让用例弹「恢复未保存内容」或按离屏 800×600 最大化。
    QTemporaryDir m_configDir;
};

void TestMainWindowMenu::initTestCase() {
    QVERIFY(m_configDir.isValid());
    qputenv("APPDATA", m_configDir.path().toLocal8Bit());
    QCoreApplication::setApplicationVersion(QStringLiteral("6.1.4"));
}

void TestMainWindowMenu::fileMenuHasNewAndLifecycle() {
    MainWindow window;
    QAction* newDoc = window.findChild<QAction*>(QStringLiteral("fileNewAction"));
    QVERIFY2(newDoc, "文件菜单缺少「新建」");
    QCOMPARE(newDoc->shortcut(), QKeySequence(QKeySequence::New));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("fileNewFromTemplateAction")));
    QVERIFY2(window.findChild<QAction*>(QStringLiteral("fileCloseDocumentAction")),
             "文件菜单缺少「关闭文档」");
    QVERIFY2(window.findChild<QAction*>(QStringLiteral("fileQuitAction")), "文件菜单缺少「退出」");
    QVERIFY(window.findChild<QAction*>(QStringLiteral("fileSettingsAction")));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("fileExportPdfCopyAction")));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("filePrintAction")));
}

void TestMainWindowMenu::editMenuHasClipboardAndFind() {
    MainWindow window;
    for (const char* name : {"editCutAction", "editCopyAction", "editPasteAction",
                             "editSelectAllAction"}) {
        QVERIFY2(window.findChild<QAction*>(QString::fromLatin1(name)),
                 qPrintable(QStringLiteral("编辑菜单缺少 %1").arg(QString::fromLatin1(name))));
    }
    QAction* find = window.findChild<QAction*>(QStringLiteral("editFindReplaceAction"));
    QVERIFY2(find, "编辑菜单缺少「查找与替换」");
    QCOMPARE(find->shortcut(), QKeySequence(QKeySequence::Find));
}

void TestMainWindowMenu::viewMenuHasLayoutRecovery() {
    MainWindow window;
    QVERIFY2(window.findChild<QAction*>(QStringLiteral("viewResetLayoutAction")),
             "视图菜单缺少「重置布局」");
    QVERIFY2(window.findChild<QAction*>(QStringLiteral("viewFocusWritingAction")),
             "视图菜单缺少「专注写作」");
}

void TestMainWindowMenu::windowTitleShowsFullVersion() {
    MainWindow window;
    // 之前用 section('.', 0, 1) 截断成 "v6.1"，标题栏显示不全。
    QVERIFY2(window.windowTitle().contains(QStringLiteral("6.1.4")),
             qPrintable(window.windowTitle()));
    QVERIFY2(!window.windowTitle().contains(QStringLiteral("PaperStudio")),
             qPrintable(window.windowTitle()));
}

void TestMainWindowMenu::windowCannotCollapseBelowMinimum() {
    MainWindow window;
    // P1-7：窗口曾塌成 160×28（客户区 0×0）且 12 秒不恢复。
    QVERIFY2(window.minimumWidth() >= 960, qPrintable(QString::number(window.minimumWidth())));
    QVERIFY2(window.minimumHeight() >= 640, qPrintable(QString::number(window.minimumHeight())));
    window.resize(160, 28);
    QVERIFY(window.width() >= window.minimumWidth());
    QVERIFY(window.height() >= window.minimumHeight());
}

void TestMainWindowMenu::commandLineFileKeepsWindowSize() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString tex = dir.filePath(QStringLiteral("paper_full.tex"));
    QFile file(tex);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write("\\section{命令行打开}\n\n正文。\n");
    file.close();

    // 构造期加载文档：show() 之后窗口必须仍是可用尺寸，而不是 160×28。
    MainWindow window(tex);
    window.show();
    QTest::qWait(150);
    QVERIFY2(window.width() >= window.minimumWidth(), qPrintable(QString::number(window.width())));
    QVERIFY2(window.height() >= window.minimumHeight(), qPrintable(QString::number(window.height())));
    QVERIFY2(window.windowTitle().contains(QStringLiteral("paper_full.tex")),
             qPrintable(window.windowTitle()));
    window.hide();
}

void TestMainWindowMenu::modeActionsStayInSyncWithShell() {
    // P1-9：按钮显示「代码模式」选中，界面却仍是 Word 外壳，之后两次点击都失效。
    MainWindow window;
    auto* source = window.findChild<QAction*>(QStringLiteral("viewModeSourceAction"));
    auto* visual = window.findChild<QAction*>(QStringLiteral("viewModeVisualAction"));
    QVERIFY(source && visual);

    QCOMPARE(window.viewMode(), 0);
    visual->trigger();
    QCOMPARE(window.viewMode(), 1);
    QVERIFY(visual->isChecked());
    QVERIFY(!source->isChecked());

    // 重复点击同一按钮：不应把界面与状态搞错，也不应变成「两个按钮都点不动」。
    visual->trigger();
    QCOMPARE(window.viewMode(), 1);
    QVERIFY(visual->isChecked());

    source->trigger();
    QCOMPARE(window.viewMode(), 0);
    QVERIFY(source->isChecked());
    QVERIFY(!visual->isChecked());

    // 直接改回按钮状态（模拟自动化工具的 toggle）后自愈：界面必须跟随唯一状态源。
    visual->setChecked(true);
    window.findChild<QAction*>(QStringLiteral("viewModeSourceAction"))->trigger();
    QCOMPARE(window.viewMode(), 0);
    QVERIFY(source->isChecked());
}

void TestMainWindowMenu::compileMenuHasControlActions() {
    // 第二批：编译菜单此前只有「编译 PDF」一项，出错后既不能停也不能清理。
    MainWindow window;
    for (const char* name : {"compileStopAction", "compileShowLogAction",
                             "compileCleanAction", "compileEngineSettingsAction",
                             "compileEngineCheckAction"}) {
        QVERIFY2(window.findChild<QAction*>(QString::fromLatin1(name)),
                 qPrintable(QString::fromLatin1(name)));
    }
}

void TestMainWindowMenu::viewMenuGroupsPanelActions() {
    MainWindow window;
    QMenu* panel = window.findChild<QMenu*>(QStringLiteral("viewPanelMenu"));
    QVERIFY2(panel, "视图菜单应有「面板」子菜单");
    QVERIFY(panel->actions().size() >= 3);
    // 模式动作必须仍然可达（放进子菜单后不能丢）。
    QVERIFY(window.findChild<QAction*>(QStringLiteral("viewModeSourceAction")));
    QVERIFY(window.findChild<QAction*>(QStringLiteral("viewModeVisualAction")));
}

void TestMainWindowMenu::helpMenuOpensWelcomePage() {
    // 6.1.4（报告 #14）：帮助 → 欢迎页，随时可以回到四选一入口。
    MainWindow window;
    auto* welcome = window.findChild<QAction*>(QStringLiteral("helpWelcomeAction"));
    QVERIFY2(welcome, "帮助菜单缺少「欢迎页」");
    welcome->trigger();
    QWidget* central = window.centralWidget();
    QVERIFY(central);
    QCOMPARE(central->objectName(), QStringLiteral("welcomePage"));
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("welcomeNewButton")));
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("welcomeOpenButton")));
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("welcomeTemplateButton")));
    QVERIFY(window.findChild<QPushButton*>(QStringLiteral("welcomeSampleButton")));
}

void TestMainWindowMenu::welcomePageStartsNewDocument() {
    MainWindow window;
    window.findChild<QAction*>(QStringLiteral("helpWelcomeAction"))->trigger();
    auto* newButton = window.findChild<QPushButton*>(QStringLiteral("welcomeNewButton"));
    QVERIFY(newButton);
    QTest::mouseClick(newButton, Qt::LeftButton);

    QWidget* central = window.centralWidget();
    QVERIFY(central);
    QVERIFY2(central->objectName() != QStringLiteral("welcomePage"),
             "点击「新建空白论文」后应回到编辑器外壳");
    QVERIFY2(window.windowTitle().contains(QStringLiteral("未命名")),
             qPrintable(window.windowTitle()));
}

QTEST_MAIN(TestMainWindowMenu)
#include "test_mainwindow_menu.moc"
