#include <QtTest>
#include <QApplication>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>

#include "BibEntry.h"
#include "BibliographyPanel.h"
#include "LocalLibrary.h"

using namespace PaperStudio::Bib;

class TestBibDetailGui : public QObject {
    Q_OBJECT

private slots:
    void clickingEntryShowsEndNoteStyleDetails();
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

QTEST_MAIN(TestBibDetailGui)
#include "test_bib_detail_gui.moc"
