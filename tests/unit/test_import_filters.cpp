#include <QtTest>
#include <QTemporaryDir>
#include <QFile>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include "ReferenceImporter.h"
#include "ImportFilter.h"
#include "ReferenceExporter.h"

using namespace PaperStudio::Bib;

class TestImportFilters : public QObject {
    Q_OBJECT
private slots:
    void formatDetection();
    void nbibParsing();
    void ciwParsing();
    void filterRegistryAndRename();
    void bookToJournalPreprocessing();
    void exportRoundTrip();
    void gb18030ChineseTitle();
};

void TestImportFilters::formatDetection() {
    QCOMPARE(ReferenceImporter::detectFormat(QByteArray(), QStringLiteral("x.nbib")),
             ReferenceImporter::Format::Nbib);
    QCOMPARE(ReferenceImporter::detectFormat(QByteArray(), QStringLiteral("x.CIW")),
             ReferenceImporter::Format::Ciw);
    QCOMPARE(ReferenceImporter::formatName(ReferenceImporter::Format::Nbib),
             QStringLiteral("PubMed/NLM"));

    const QByteArray nbib("PMID- 12345\r\nTI  - A PubMed Paper\r\nAU  - Smith, J\r\n");
    QCOMPARE(ReferenceImporter::detectFormat(nbib), ReferenceImporter::Format::Nbib);
    const QByteArray ciw("FN Thomson Reuters\nPT Journal\nAU Smith, J\nTI A WoS Paper\nER \n");
    QCOMPARE(ReferenceImporter::detectFormat(ciw), ReferenceImporter::Format::Ciw);
}

void TestImportFilters::nbibParsing() {
    QByteArray data;
    data.append("PMID- 12345678\r\n");
    data.append("TI  - Deep Learning for Science\r\n");
    data.append("AU  - Zhang, San\r\n");
    data.append("AU  - Li, Si\r\n");
    data.append("JT  - Nature Methods\r\n");
    data.append("DP  - 2021 Mar\r\n");
    data.append("VI  - 18\r\n");
    data.append("IP  - 3\r\n");
    data.append("PG  - 245-256\r\n");
    data.append("LID - 10.1038/s41592-021-01111-x [doi]\r\n");
    data.append("AB  - An abstract here.\r\n");

    const ImportResult r = ReferenceImporter::parseNbibData(data);
    QCOMPARE(r.entries.size(), 1);
    const BibEntry& e = r.entries.first();
    QCOMPARE(e.title(), QStringLiteral("Deep Learning for Science"));
    QCOMPARE(e.get(QStringLiteral("journal")), QStringLiteral("Nature Methods"));
    QCOMPARE(e.year(), QStringLiteral("2021"));
    QCOMPARE(e.get(QStringLiteral("doi")), QStringLiteral("10.1038/s41592-021-01111-x"));
    QVERIFY(e.authors().size() == 2);
    QCOMPARE(e.source, QStringLiteral("pubmed"));
}

void TestImportFilters::ciwParsing() {
    QByteArray data;
    data.append("FN Thomson Reuters Web of Science\n");
    data.append("VR 1.0\n");
    data.append("PT Journal\n");
    data.append("AU Zhang, San\n");
    data.append("AU Li, Si\n");
    data.append("TI Quantum Computing Review\n");
    data.append("SO Nature Reviews Physics\n");
    data.append("PY 2022\n");
    data.append("VL 4\n");
    data.append("DO 10.1038/s42254-022-00444-5\n");
    data.append("ER \n");

    const ImportResult r = ReferenceImporter::parseCiwData(data);
    QCOMPARE(r.entries.size(), 1);
    const BibEntry& e = r.entries.first();
    QCOMPARE(e.title(), QStringLiteral("Quantum Computing Review"));
    QCOMPARE(e.get(QStringLiteral("journal")), QStringLiteral("Nature Reviews Physics"));
    QCOMPARE(e.year(), QStringLiteral("2022"));
    QCOMPARE(e.source, QStringLiteral("webofscience"));
}

void TestImportFilters::filterRegistryAndRename() {
    auto& registry = ImportFilterRegistry::instance();
    registry.resetToDefaults();
    QVERIFY(registry.ids().contains(QStringLiteral("endnote-import")));
    QVERIFY(registry.ids().contains(QStringLiteral("pubmed-nlm")));

    const ImportFilter f = registry.find(QStringLiteral("pubmed-nlm"));
    QCOMPARE(f.format, ReferenceImporter::Format::Nbib);
    QVERIFY(f.suffixes.contains(QStringLiteral("nbib")));

    QVERIFY(registry.rename(QStringLiteral("pubmed-nlm"), QStringLiteral("我的 PubMed")));
    QCOMPARE(registry.find(QStringLiteral("pubmed-nlm")).name, QStringLiteral("我的 PubMed"));
    registry.resetToDefaults();
    QCOMPARE(registry.find(QStringLiteral("pubmed-nlm")).name, QStringLiteral("PubMed (NLM)"));
}

void TestImportFilters::bookToJournalPreprocessing() {
    ImportResult r;
    BibEntry e;
    e.type = QStringLiteral("misc");
    e.fields.insert(QStringLiteral("title"), QStringLiteral("中文论文标题"));
    e.fields.insert(QStringLiteral("booktitle"), QStringLiteral("软件学报"));
    r.entries.append(e);

    const ImportFilter f = ImportFilterRegistry::instance().find(QStringLiteral("cnki-enw"));
    QVERIFY(f.fixedBookToJournal);
    ImportFilterRegistry::applyPreprocessing(&r, f);
    QCOMPARE(r.entries.first().get(QStringLiteral("journal")), QStringLiteral("软件学报"));
    QVERIFY(r.entries.first().get(QStringLiteral("booktitle")).isEmpty());
    QCOMPARE(r.entries.first().type, QStringLiteral("article"));
}

void TestImportFilters::exportRoundTrip() {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = QStringLiteral("test2020");
    e.fields.insert(QStringLiteral("title"), QStringLiteral("Export Test Paper"));
    e.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San and Li, Si"));
    e.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of Tests"));
    e.fields.insert(QStringLiteral("year"), QStringLiteral("2020"));
    e.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1000/test"));

    const QString ris = ReferenceExporter::writeRis({e});
    QVERIFY(ris.contains(QStringLiteral("TY  - JOUR")));
    QVERIFY(ris.contains(QStringLiteral("TI  - Export Test Paper")));
    QVERIFY(ris.contains(QStringLiteral("DO  - 10.1000/test")));

    const ImportResult reimported = ReferenceImporter::fromData(ris.toUtf8(),
                                                                  ReferenceImporter::Format::Ris);
    QCOMPARE(reimported.entries.size(), 1);
    QCOMPARE(reimported.entries.first().title(), QStringLiteral("Export Test Paper"));

    const QString enw = ReferenceExporter::writeEnw({e});
    QVERIFY(enw.contains(QStringLiteral("%T Export Test Paper")));
    QVERIFY(enw.contains(QStringLiteral("%8 10.1000/test")));
}

void TestImportFilters::gb18030ChineseTitle() {
    // 构造 GB18030/GBK 编码的 EndNote 题录，验证自动识别
    const QString title = QStringLiteral("中文文献标题测试");
#ifdef Q_OS_WIN
    const QString line = QStringLiteral("%T ") + title + QStringLiteral("\n");
    const int len = WideCharToMultiByte(936, 0, reinterpret_cast<const wchar_t*>(line.utf16()),
                                        line.size(), nullptr, 0, nullptr, nullptr);
    QVERIFY(len > 0);
    QByteArray encoded(len, Qt::Uninitialized);
    WideCharToMultiByte(936, 0, reinterpret_cast<const wchar_t*>(line.utf16()),
                        line.size(), encoded.data(), len, nullptr, nullptr);
#else
    const QByteArray encoded = (QStringLiteral("%T ") + title + QStringLiteral("\n")).toUtf8();
#endif
    const ImportResult r = ReferenceImporter::fromData(encoded, ReferenceImporter::Format::Enw);
    QCOMPARE(r.entries.size(), 1);
    QCOMPARE(r.entries.first().title(), title);
}

QTEST_MAIN(TestImportFilters)
#include "test_import_filters.moc"
