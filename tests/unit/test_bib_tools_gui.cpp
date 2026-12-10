#include <QtTest>

#include <QComboBox>
#include <QDir>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTableWidget>
#include <QTreeWidgetItem>
#include <QTemporaryDir>

#include "BibEntry.h"
#include "BibGroupTree.h"
#include "BibToolsDialog.h"
#include "LocalLibrary.h"
#include "SmartGroup.h"

using namespace PaperStudio::Bib;

namespace {

BibEntry makeEntry(const QString& key, const QString& title, const QString& author,
                   const QString& year) {
    BibEntry entry;
    entry.type = QStringLiteral("article");
    entry.key = key;
    entry.fields.insert(QStringLiteral("title"), title);
    entry.fields.insert(QStringLiteral("author"), author);
    entry.fields.insert(QStringLiteral("year"), year);
    entry.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of Samples"));
    return entry;
}

LocalLibrary* seedLibrary(QTemporaryDir* dir) {
    auto* library = new LocalLibrary(dir->filePath(QStringLiteral("refs.bib")));
    library->add(makeEntry(QStringLiteral("alpha2020"),
                           QStringLiteral("Alpha semantics and citation ordering"),
                           QStringLiteral("Zhang San"), QStringLiteral("2020")));
    library->add(makeEntry(QStringLiteral("beta2018"),
                           QStringLiteral("Beta filtered indexing methods"),
                           QStringLiteral("Li Si"), QStringLiteral("2018")));
    library->add(makeEntry(QStringLiteral("gamma2023"),
                           QStringLiteral("Gamma layout preservation"),
                           QStringLiteral("Wang Wu"), QStringLiteral("2023")));
    library->setRating(QStringLiteral("alpha2020"), 5);
    library->setTags(QStringLiteral("alpha2020"), {QStringLiteral("重点")});
    library->setRead(QStringLiteral("alpha2020"), true);
    return library;
}

} // namespace

class TestBibToolsGui : public QObject {
    Q_OBJECT

private slots:
    void advancedSearchAppliesStructuredFilters();
    void smartGroupRulesPersistToSidecar();
    void validationListsProblemEntries();
    void previewShowsMissingCitationKeys();
    void groupTreeExposesSmartGroupNodes();
};

void TestBibToolsGui::advancedSearchAppliesStructuredFilters() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<LocalLibrary> library(seedLibrary(&dir));

    paper::BibToolsDialog dlg(library.data(), QString(), QStringLiteral("gbt7714"),
                              paper::BibToolsDialog::AdvancedSearch);
    auto* phrases = dlg.findChild<QLineEdit*>(QStringLiteral("bibQueryPhrases"));
    auto* tags = dlg.findChild<QLineEdit*>(QStringLiteral("bibQueryTags"));
    auto* minRating = dlg.findChild<QSpinBox*>(QStringLiteral("bibQueryMinRating"));
    auto* yearFrom = dlg.findChild<QSpinBox*>(QStringLiteral("bibQueryYearFrom"));
    QVERIFY(phrases && tags && minRating && yearFrom);

    phrases->setText(QStringLiteral("Alpha"));
    tags->setText(QStringLiteral("重点"));
    minRating->setValue(4);
    yearFrom->setValue(2019);

    const LibraryQuery q = dlg.buildQuery();
    QCOMPARE(q.minRating, 4);
    QCOMPARE(q.yearFrom, 2019);
    QCOMPARE(q.tags, QStringList{QStringLiteral("重点")});

    QSignalSpy spy(&dlg, &paper::BibToolsDialog::queryAccepted);
    dlg.applyQuery();
    QCOMPARE(spy.count(), 1);
    QVERIFY(dlg.lastQueryKeys().contains(QStringLiteral("alpha2020")));
    QVERIFY(!dlg.lastQueryKeys().contains(QStringLiteral("beta2018")));
    QVERIFY(!dlg.lastQueryKeys().contains(QStringLiteral("gamma2023")));
}

void TestBibToolsGui::smartGroupRulesPersistToSidecar() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<LocalLibrary> library(seedLibrary(&dir));

    paper::BibToolsDialog dlg(library.data(), QString(), QStringLiteral("gbt7714"),
                              paper::BibToolsDialog::SmartGroups);
    auto* name = dlg.findChild<QLineEdit*>(QStringLiteral("bibSmartGroupName"));
    auto* addRule = dlg.findChild<QPushButton*>(QStringLiteral("bibSmartGroupAddRule"));
    auto* table = dlg.findChild<QTableWidget*>(QStringLiteral("bibSmartGroupRules"));
    QVERIFY(name && addRule && table);

    name->setText(QStringLiteral("2019 年及以后"));
    addRule->click();
    QCOMPARE(table->rowCount(), 1);

    auto* fieldCombo = qobject_cast<QComboBox*>(table->cellWidget(0, 0));
    auto* opCombo = qobject_cast<QComboBox*>(table->cellWidget(0, 1));
    QVERIFY(fieldCombo && opCombo && table->item(0, 2));
    fieldCombo->setCurrentIndex(fieldCombo->findData(QLatin1String(SmartField::Year)));
    opCombo->setCurrentIndex(opCombo->findData(QLatin1String(SmartOp::GreaterEqual)));
    table->item(0, 2)->setText(QStringLiteral("2019"));

    QSignalSpy changed(&dlg, &paper::BibToolsDialog::smartGroupsChanged);
    dlg.saveSmartGroup();
    QCOMPARE(changed.count(), 1);
    QCOMPARE(library->smartGroups().groups().size(), 1);

    const QString id = library->smartGroups().groups().first().id;
    const QStringList members = library->smartGroups().keysOf(id, library->allIncludingTrashed());
    QVERIFY(members.contains(QStringLiteral("alpha2020")));
    QVERIFY(members.contains(QStringLiteral("gamma2023")));
    QVERIFY(!members.contains(QStringLiteral("beta2018")));

    QString saveError;
    QVERIFY2(library->saveChecked(&saveError), qPrintable(saveError));
    LocalLibrary reloaded(dir.filePath(QStringLiteral("refs.bib")));
    const LibraryState state = reloaded.load();
    QVERIFY2(state.ok(), qPrintable(state.error));
    QVERIFY(reloaded.smartGroups().contains(id));
    QCOMPARE(reloaded.smartGroups().find(id).name, QStringLiteral("2019 年及以后"));
}

void TestBibToolsGui::validationListsProblemEntries() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<LocalLibrary> library(seedLibrary(&dir));

    BibEntry broken = makeEntry(QStringLiteral("broken2021"),
                                QString(), QString(), QStringLiteral("not-a-year"));
    broken.fields.insert(QStringLiteral("doi"), QStringLiteral("invalid-doi"));
    library->add(broken);

    paper::BibToolsDialog dlg(library.data(), QString(), QStringLiteral("gbt7714"),
                              paper::BibToolsDialog::SyncValidate);
    auto* list = dlg.findChild<QListWidget*>(QStringLiteral("bibValidationList"));
    QVERIFY(list);
    dlg.validateAll();
    QVERIFY(list->count() > 0);
    bool found = false;
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->text().contains(QStringLiteral("broken2021"))) found = true;
    }
    QVERIFY2(found, "全库体检应列出问题条目 broken2021");
}

void TestBibToolsGui::previewShowsMissingCitationKeys() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<LocalLibrary> library(seedLibrary(&dir));

    const QString source = QStringLiteral(
        "\\documentclass{article}\n\\begin{document}\n"
        "首处引用 \\cite{alpha2020}，随后是断链 \\cite{ghost2020}。\n"
        "\\end{document}\n");
    paper::BibToolsDialog dlg(library.data(), source, QStringLiteral("gbt7714"),
                              paper::BibToolsDialog::BibliographyPreview);
    QVERIFY(dlg.previewMissingKeys().contains(QStringLiteral("ghost2020")));
    QVERIFY(!dlg.previewMissingKeys().contains(QStringLiteral("alpha2020")));
    QVERIFY(!dlg.previewText().isEmpty());
    QVERIFY(dlg.findChild<QObject*>(QStringLiteral("bibPreviewStatus")) != nullptr);

    dlg.setSourceText(QStringLiteral("正文 \\cite{alpha2020}。"));
    QVERIFY(dlg.previewMissingKeys().isEmpty());
}

void TestBibToolsGui::groupTreeExposesSmartGroupNodes() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QScopedPointer<LocalLibrary> library(seedLibrary(&dir));

    SmartGroup group;
    group.id = QStringLiteral("sg-recent");
    group.name = QStringLiteral("近年文献");
    SmartRule rule;
    rule.field = QLatin1String(SmartField::Year);
    rule.op = QLatin1String(SmartOp::GreaterEqual);
    rule.value = QStringLiteral("2019");
    group.rules << rule;
    SmartGroupSet set;
    QString error;
    QVERIFY2(set.add(group, &error), qPrintable(error));
    library->setSmartGroups(set);

    paper::BibGroupTree tree;
    tree.setSmartGroups(library->smartGroups());
    QTreeWidgetItem* smartRoot = nullptr;
    for (int i = 0; i < tree.topLevelItemCount(); ++i) {
        if (tree.topLevelItem(i)->text(0) == QStringLiteral("智能分组")) {
            smartRoot = tree.topLevelItem(i);
            break;
        }
    }
    QVERIFY(smartRoot != nullptr);
    QCOMPARE(smartRoot->childCount(), 1);
    QCOMPARE(smartRoot->child(0)->text(0), QStringLiteral("近年文献"));

    QSignalSpy selected(&tree, &paper::BibGroupTree::smartGroupSelected);
    tree.setCurrentItem(smartRoot->child(0));
    QCOMPARE(selected.count(), 1);
    QCOMPARE(selected.at(0).at(0).toString(), QStringLiteral("sg-recent"));
}

QTEST_MAIN(TestBibToolsGui)
#include "test_bib_tools_gui.moc"
