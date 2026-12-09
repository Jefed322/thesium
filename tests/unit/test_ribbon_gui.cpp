#include <QtTest>
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QMenu>
#include <QToolButton>

#include "RibbonBar.h"

class TestRibbonGui : public QObject {
    Q_OBJECT

private slots:
    void sixTabsAndFormatObjects();
    void tabSwitchChangesPage();
    void narrowWidthFoldsToMenu();
    void denseGroupFoldsExcessButtons();
    void ribbonContentAreaIsTallEnough();
};

void TestRibbonGui::sixTabsAndFormatObjects() {
    paper::RibbonBar bar;
    QCOMPARE(bar.tabCount(), 6);
    QCOMPARE(bar.tabText(0), QStringLiteral("开始"));
    QCOMPARE(bar.tabText(5), QStringLiteral("视图"));

    const QStringList names = {
        QStringLiteral("formatBold"), QStringLiteral("formatItalic"),
        QStringLiteral("formatUnderline"), QStringLiteral("formatStyleCombo"),
        QStringLiteral("formatFontSizeCombo"), QStringLiteral("formatColorButton"),
        QStringLiteral("formatAlignLeft"), QStringLiteral("formatAlignCenter"),
        QStringLiteral("formatAlignRight"), QStringLiteral("formatAlignJustify"),
        QStringLiteral("formatLineSpacing15"), QStringLiteral("formatLineSpacing20"),
        QStringLiteral("formatParagraphSpacing"), QStringLiteral("formatFindReplace"),
        QStringLiteral("formatListBullet"), QStringLiteral("formatListNumber"),
        QStringLiteral("insertImageSize"), QStringLiteral("refInsertCrossRef"),
        QStringLiteral("refCheckLinks"), QStringLiteral("pageMargins"),
        QStringLiteral("pageRuler"), QStringLiteral("insertTable"),
        QStringLiteral("insertImage"), QStringLiteral("formatUndo"),
        QStringLiteral("formatRedo")};

    // 用 MainWindow 同款 objectName 注册全部控件，验证 Ribbon 容器可完整承载。
    for (const QString& name : names) {
        if (name == QStringLiteral("formatStyleCombo")
            || name == QStringLiteral("formatFontSizeCombo")) {
            bar.addComboBox(0, QStringLiteral("字体"), name, {QStringLiteral("正文")});
        } else {
            bar.addAction(0, QStringLiteral("字体"), name, name);
        }
    }
    for (const QString& name : names) {
        QVERIFY2(bar.action(name) != nullptr || bar.comboBox(name) != nullptr,
                 qPrintable(name.toLocal8Bit().constData()));
    }

    bar.setSourceMode(true);
    QVERIFY(!bar.action(QStringLiteral("formatBold"))->isEnabled());
    bar.setSourceMode(false);
    QVERIFY(bar.action(QStringLiteral("formatBold"))->isEnabled());
}

void TestRibbonGui::tabSwitchChangesPage() {
    paper::RibbonBar bar;
    bar.addAction(0, QStringLiteral("g"), QStringLiteral("A"), QStringLiteral("a"));
    bar.addAction(1, QStringLiteral("g"), QStringLiteral("B"), QStringLiteral("b"));
    QCOMPARE(bar.currentTab(), 0);
    bar.setCurrentTab(1);
    QCOMPARE(bar.currentTab(), 1);
    QVERIFY(bar.action(QStringLiteral("b")) != nullptr);
}

void TestRibbonGui::narrowWidthFoldsToMenu() {
    paper::RibbonBar bar;
    // 制造足够宽的分组，确保窄宽度触发折叠
    for (int i = 0; i < 12; ++i) {
        bar.addAction(0, QStringLiteral("分组%1").arg(i),
                      QStringLiteral("按钮按钮按钮%1").arg(i),
                      QStringLiteral("wideAction%1").arg(i));
    }
    bar.setFixedWidth(1024);
    bar.resize(1024, 140);
    bar.show();
    QApplication::processEvents();

    bar.setFixedWidth(500);
    QApplication::processEvents();
    QVERIFY2(bar.foldedGroupCount(0) > 0, "窄宽度应折叠分组");
    const QMenu* menu = bar.overflowMenu(0);
    QVERIFY(menu != nullptr);
    bool found = false;
    for (QAction* a : menu->actions()) {
        if (a->objectName().startsWith(QStringLiteral("wideAction"))) { found = true; break; }
    }
    QVERIFY2(found, "折叠菜单应仍能访问被隐藏的动作");

    bar.setFixedWidth(2400);
    QApplication::processEvents();
    QVERIFY(bar.overflowButton(0)->isHidden());
}

void TestRibbonGui::denseGroupFoldsExcessButtons() {
    // P2-11：「段落」组曾塞 9 个按钮，最后一个被截断成「段间距…」。
    paper::RibbonBar bar;
    for (int i = 0; i < 9; ++i) {
        bar.addAction(0, QStringLiteral("段落"), QStringLiteral("段间距%1").arg(i),
                      QStringLiteral("paraAction%1").arg(i));
    }
    bar.setFixedWidth(1400);
    bar.show();
    QApplication::processEvents();

    int visible = 0;
    for (int i = 0; i < 9; ++i) {
        QWidget* w = bar.findChild<QWidget*>(QStringLiteral("paraAction%1").arg(i));
        if (w && w->isVisible()) ++visible;
    }
    QVERIFY2(visible <= 6, qPrintable(QString::number(visible)));
    QVERIFY2(visible >= 5, qPrintable(QString::number(visible)));

    // 折叠掉的按钮仍可从「更多」菜单访问。
    const QMenu* menu = bar.overflowMenu(0);
    QVERIFY(menu != nullptr);
    int menuItems = 0;
    for (QAction* a : menu->actions()) {
        if (a->objectName().startsWith(QStringLiteral("paraAction"))) ++menuItems;
    }
    QCOMPARE(menuItems, 9 - visible);
    QVERIFY(!bar.overflowButton(0)->isHidden());
}

void TestRibbonGui::ribbonContentAreaIsTallEnough() {
    paper::RibbonBar bar;
    bar.addAction(0, QStringLiteral("字体"), QStringLiteral("B"), QStringLiteral("formatBold"));
    bar.resize(1200, 200);
    bar.show();
    QApplication::processEvents();

    QWidget* pages = bar.findChild<QWidget*>(QStringLiteral("ribbonPages"));
    QVERIFY(pages);
    // 原内容区只有 64px，按钮被压到 22px 高。
    QVERIFY2(pages->height() >= 88, qPrintable(QString::number(pages->height())));

    QToolButton* bold = bar.findChild<QToolButton*>(QStringLiteral("formatBold"));
    QVERIFY(bold);
    QVERIFY2(bold->height() >= 28, qPrintable(QString::number(bold->height())));
    // 文字不得被截断成省略号。
    QVERIFY(!bold->text().contains(QChar(0x2026)));
}

QTEST_MAIN(TestRibbonGui)
#include "test_ribbon_gui.moc"
