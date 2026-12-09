// 主窗口菜单结构回归：6.1.2 依据实机体验报告补齐了「新建」「剪贴板」「查找替换」「重置布局」。
#include <QtTest>

#include <QAction>
#include <QApplication>

#include "MainWindow.h"

class TestMainWindowMenu : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void fileMenuHasNewAndLifecycle();
    void editMenuHasClipboardAndFind();
    void viewMenuHasLayoutRecovery();
    void windowTitleShowsFullVersion();
};

void TestMainWindowMenu::initTestCase() {
    QCoreApplication::setApplicationVersion(QStringLiteral("6.1.2"));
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
    QVERIFY2(window.windowTitle().contains(QStringLiteral("6.1.2")),
             qPrintable(window.windowTitle()));
    QVERIFY2(!window.windowTitle().contains(QStringLiteral("PaperStudio")),
             qPrintable(window.windowTitle()));
}

QTEST_MAIN(TestMainWindowMenu)
#include "test_mainwindow_menu.moc"
