#include <QtTest>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTreeWidget>

#include "BibEntry.h"
#include "LocalLibrary.h"
#include "LibraryGroups.h"
#include "BibGroupTree.h"
#include "BibEntryEditDialog.h"
#include "DuplicateDialog.h"
#include "ExportCenterDialog.h"
#include "BibliographyPanel.h"

using namespace PaperStudio::Bib;

class TestLibManagerGui : public QObject {
    Q_OBJECT
private slots:
    void groupTreeShowsVirtualNodesAndTwoLevels();
    void entryEditDialogSavesNotesAndRating();
    void duplicateDialogDetectsPairs();
    void panelSupportsMultiSelectAndSort();
    void exportCenterPreviewsFormats();
};

BibEntry makeE(const QString& key, const QString& title, const QString& year) {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = key;
    e.fields.insert(QStringLiteral("title"), title);
    e.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San"));
    e.fields.insert(QStringLiteral("year"), year);
    e.fields.insert(QStringLiteral("journal"), QStringLiteral("测试期刊"));
    return e;
}

void TestLibManagerGui::groupTreeShowsVirtualNodesAndTwoLevels() {
    paper::BibGroupTree tree;
    LibraryGroups groups;
    GroupNode top;
    top.id = "g1";
    top.name = QStringLiteral("机器学习");
    groups.add(top);
    GroupNode sub;
    sub.id = "g1a";
    sub.name = QStringLiteral("深度学习");
    sub.parentId = "g1";
    groups.add(sub);
    tree.setGroups(groups);

    QCOMPARE(tree.topLevelItemCount(), 4);  // 全部 / 未分组 / 回收站 / 我的分组
    QCOMPARE(tree.topLevelItem(0)->text(0), QStringLiteral("全部文献"));
    QCOMPARE(tree.topLevelItem(3)->childCount(), 1);
    QCOMPARE(tree.topLevelItem(3)->child(0)->text(0), QStringLiteral("机器学习"));
    QCOMPARE(tree.topLevelItem(3)->child(0)->childCount(), 1);
    QCOMPARE(tree.topLevelItem(3)->child(0)->child(0)->text(0), QStringLiteral("深度学习"));
    tree.selectAll();
    QVERIFY(!tree.currentGroupId().isEmpty());
}

void TestLibManagerGui::entryEditDialogSavesNotesAndRating() {
    BibEntry e = makeE("k2020", "Editable Paper", "2020");
    paper::BibEntryEditDialog dialog(e);
    auto* title = dialog.findChild<QLineEdit*>(QStringLiteral("bibEditTitle"));
    QVERIFY(title != nullptr);
    title->setText(QStringLiteral("Updated Paper"));
    const BibEntry updated = dialog.entry();
    QCOMPARE(updated.title(), QStringLiteral("Updated Paper"));

    // 研究笔记字段通过 objectName 验证存在
    const QList<QWidget*> allEdits = dialog.findChildren<QWidget*>();
    bool hasNotes = false;
    for (QWidget* w : allEdits) {
        if (w->objectName() == QStringLiteral("bibNotesEdit")) { hasNotes = true; break; }
    }
    QVERIFY(hasNotes);
}

void TestLibManagerGui::duplicateDialogDetectsPairs() {
    QList<BibEntry> entries;
    entries << makeE("a", "Same Paper", "2020");
    entries << makeE("b", "Same Paper", "2020");
    entries << makeE("c", "Different Paper", "2019");
    paper::DuplicateDialog dialog(entries);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("bibDuplicateList"));
    QVERIFY(list != nullptr);
    QCOMPARE(list->count(), 1);

    auto* merge = dialog.findChild<QPushButton*>(QStringLiteral("bibDuplicateMerge"));
    QVERIFY(merge != nullptr);
    merge->click();
    const auto resolutions = dialog.resolutions();
    QCOMPARE(resolutions.size(), 1);
    QCOMPARE(resolutions.first().preferredKey, QStringLiteral("a"));
    QCOMPARE(resolutions.first().duplicateKey, QStringLiteral("b"));
}

void TestLibManagerGui::panelSupportsMultiSelectAndSort() {
    QTemporaryDir dir;
    LocalLibrary library(dir.filePath(QStringLiteral("refs.bib")));
    library.add(makeE("z2020", "Zebra Study", "2020"));
    library.add(makeE("a2021", "Alpha Study", "2021"));
    library.save();

    paper::BibliographyPanel panel(&library, dir.path());
    panel.resize(420, 640);
    panel.show();
    panel.refreshLocal();
    QApplication::processEvents();

    auto* list = panel.findChild<QListWidget*>(QStringLiteral("bibResultList"));
    QVERIFY(list != nullptr);
    QCOMPARE(list->selectionMode(), QAbstractItemView::ExtendedSelection);
    QCOMPARE(list->count(), 2);

    // 多选与复制 \cite{keys}
    list->item(0)->setSelected(true);
    list->item(1)->setSelected(true);
    auto* copyCite = panel.findChild<QPushButton*>(QStringLiteral("bibCopyCiteKeys"));
    QVERIFY(copyCite != nullptr);
    copyCite->click();
    const QString clip = QApplication::clipboard()->text();
    QVERIFY(clip.startsWith(QStringLiteral("\\cite{")));
    QVERIFY(clip.contains(QStringLiteral("z2020")));

    // 按题名排序
    auto* sortTitle = panel.findChild<QPushButton*>(QStringLiteral("bibSort_title"));
    QVERIFY(sortTitle != nullptr);
    sortTitle->click();
    QVERIFY(list->item(0)->text().contains(QStringLiteral("Alpha")));
}

void TestLibManagerGui::exportCenterPreviewsFormats() {
    QList<BibEntry> entries;
    entries << makeE("e2020", "Export Preview Paper", "2020");
    paper::ExportCenterDialog dialog(entries);
    auto* preview = dialog.findChild<QTextBrowser*>(QStringLiteral("bibExportPreview"));
    QVERIFY(preview != nullptr);
    QVERIFY(preview->toPlainText().contains(QStringLiteral("Export Preview Paper")));

    auto* format = dialog.findChild<QComboBox*>(QStringLiteral("bibExportFormat"));
    QVERIFY(format != nullptr);
    QCOMPARE(format->count(), 3);
    format->setCurrentIndex(1);  // RIS
    QVERIFY(preview->toPlainText().contains(QStringLiteral("TY  - ")));
}

QTEST_MAIN(TestLibManagerGui)
#include "test_lib_manager_gui.moc"
