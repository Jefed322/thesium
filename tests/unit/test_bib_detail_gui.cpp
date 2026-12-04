#include <QtTest>
#include <QApplication>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextBrowser>

#include "BibEntry.h"
#include "BibliographyPanel.h"
#include "CitationMetadataCompleter.h"
#include "LocalLibrary.h"

using namespace PaperStudio::Bib;

class TestBibDetailGui : public QObject {
    Q_OBJECT

private slots:
    void clickingEntryShowsEndNoteStyleDetails();
    void metadataCompletionFillsMissingFields();
    void listAndDetailFollowCitationStyle();
};

void TestBibDetailGui::clickingEntryShowsEndNoteStyleDetails() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LocalLibrary library(dir.filePath(QStringLiteral("refs.bib")));

    BibEntry entry;
    entry.type = QStringLiteral("article");
    entry.key = QStringLiteral("zhang2025");
    entry.fields.insert(QStringLiteral("title"), QStringLiteral("语义同步与格式保真方法"));
    entry.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang San and Li Si"));
    entry.fields.insert(QStringLiteral("year"), QStringLiteral("2025"));
    entry.fields.insert(QStringLiteral("journal"), QStringLiteral("软件学报"));
    entry.fields.insert(QStringLiteral("volume"), QStringLiteral("36"));
    entry.fields.insert(QStringLiteral("number"), QStringLiteral("4"));
    entry.fields.insert(QStringLiteral("pages"), QStringLiteral("1--12"));
    entry.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1000/example.2025"));
    entry.fields.insert(QStringLiteral("abstract"), QStringLiteral("提出一种双向同步与格式保真方法。"));
    entry.tags << QStringLiteral("重点");
    library.add(entry);

    paper::BibliographyPanel panel(&library, dir.path());
    panel.resize(360, 640);
    panel.show();
    panel.refreshLocal();
    QApplication::processEvents();

    QCOMPARE(panel.windowTitle(), QStringLiteral("文献"));
    auto* list = panel.findChild<QListWidget*>(QStringLiteral("bibResultList"));
    auto* detail = panel.findChild<QTextBrowser*>(QStringLiteral("bibDetailView"));
    auto* copyBib = panel.findChild<QPushButton*>(QStringLiteral("copyBibtex"));
    QVERIFY(list && detail && copyBib);
    QCOMPARE(list->count(), 1);

    list->setCurrentRow(0);
    QApplication::processEvents();

    const QString html = detail->toHtml();
    QVERIFY2(html.contains(QStringLiteral("语义同步与格式保真方法")), qPrintable(html));
    QVERIFY2(html.contains(QStringLiteral("软件学报")), qPrintable(html));
    QVERIFY2(html.contains(QStringLiteral("10.1000/example.2025")), qPrintable(html));
    QVERIFY2(html.contains(QStringLiteral("提出一种双向同步与格式保真方法")), qPrintable(html));
    QVERIFY2(html.contains(QStringLiteral("zhang2025")), qPrintable(html));
    QVERIFY(copyBib->isEnabled());

    list->setCurrentRow(-1);
    QApplication::processEvents();
    QVERIFY(detail->toPlainText().contains(QStringLiteral("单击上方")));
    QVERIFY(!copyBib->isEnabled());
}

void TestBibDetailGui::metadataCompletionFillsMissingFields() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LocalLibrary library(dir.filePath(QStringLiteral("refs.bib")));

    BibEntry sparse;
    sparse.type = QStringLiteral("article");
    sparse.key = QStringLiteral("zhang2025");
    sparse.fields.insert(QStringLiteral("title"), QStringLiteral("语义同步与格式保真方法"));
    sparse.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1000/example.2025"));
    library.add(sparse);

    NormalizedRecord online;
    online.source = QStringLiteral("crossref");
    online.title = sparse.title();
    online.authors << QStringLiteral("Zhang San") << QStringLiteral("Li Si");
    online.year = QStringLiteral("2025");
    online.venue = QStringLiteral("软件学报");
    online.doi = sparse.doi();

    const MetadataCompletionReport report =
        CitationMetadataCompleter::completeLibrary(&library, {online});
    QCOMPARE(report.scanned, 1);
    QCOMPARE(report.completed, 1);
    QVERIFY(report.fieldsFilled >= 3);

    const BibEntry* completed = library.get(QStringLiteral("zhang2025"));
    QVERIFY(completed);
    QCOMPARE(completed->authors().size(), 2);
    QCOMPARE(completed->year(), QStringLiteral("2025"));
    QCOMPARE(completed->get(QStringLiteral("journal")), QStringLiteral("软件学报"));
}

void TestBibDetailGui::listAndDetailFollowCitationStyle() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LocalLibrary library(dir.filePath(QStringLiteral("refs.bib")));

    BibEntry entry;
    entry.type = QStringLiteral("article");
    entry.key = QStringLiteral("zhang2025");
    entry.fields.insert(QStringLiteral("title"), QStringLiteral("语义同步与格式保真方法"));
    entry.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San and Li, Si"));
    entry.fields.insert(QStringLiteral("year"), QStringLiteral("2025"));
    entry.fields.insert(QStringLiteral("journal"), QStringLiteral("软件学报"));
    library.add(entry);

    paper::BibliographyPanel panel(&library, dir.path());
    panel.refreshLocal();
    auto* list = panel.findChild<QListWidget*>(QStringLiteral("bibResultList"));
    auto* detail = panel.findChild<QTextBrowser*>(QStringLiteral("bibDetailView"));
    auto* style = panel.findChild<QComboBox*>(QStringLiteral("citationStyleCombo"));
    auto* apply = panel.findChild<QPushButton*>(QStringLiteral("applyCitationFormat"));
    QVERIFY(list && detail && style && apply);

    style->setCurrentIndex(style->findData(QStringLiteral("gbt7714")));
    QApplication::processEvents();
    list->setCurrentRow(0);
    QApplication::processEvents();
    const QString numericText = list->item(0)->text();
    QVERIFY(numericText.contains(QStringLiteral("zhang2025")));

    style->setCurrentIndex(style->findData(QStringLiteral("apa")));
    QApplication::processEvents();
    const QString apaText = list->item(0)->text();
    QVERIFY2(apaText != numericText, qPrintable(apaText));
    QVERIFY(apaText.contains(QStringLiteral("Zhang")));
    QVERIFY(detail->toPlainText().contains(QStringLiteral("APA 7th")));

    QSignalSpy spy(&panel, &paper::BibliographyPanel::citationFormatRefreshRequested);
    apply->click();
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("apa"));
}

QTEST_MAIN(TestBibDetailGui)
#include "test_bib_detail_gui.moc"
