#include "../../src/bibliography/ReferenceImporter.h"

#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

using namespace PaperStudio::Bib;

class TestReferenceImport : public QObject {
    Q_OBJECT

private slots:
    void detectFormat();
    void enwGolden();
    void risGolden();
    void bibGolden();
    void badInput();
};

void TestReferenceImport::detectFormat() {
    const QByteArray bib = QByteArray("@article{a, title={T}}\n");
    const QByteArray enw = QByteArray("%T Title\n%A Doe, Jane\n");
    const QByteArray ris = QByteArray("TY  - JOUR\nTI  - Title\nER  - \n");

    auto asInt = [](ReferenceImporter::Format f) { return static_cast<int>(f); };
    QCOMPARE(asInt(ReferenceImporter::detectFormat(bib)),
             asInt(ReferenceImporter::Format::Bib));
    QCOMPARE(asInt(ReferenceImporter::detectFormat(enw)),
             asInt(ReferenceImporter::Format::Enw));
    QCOMPARE(asInt(ReferenceImporter::detectFormat(ris)),
             asInt(ReferenceImporter::Format::Ris));
    QCOMPARE(asInt(ReferenceImporter::detectFormat(QByteArray("hello"))),
             asInt(ReferenceImporter::Format::Unknown));
    QCOMPARE(asInt(ReferenceImporter::detectFormat(QByteArray(), QStringLiteral("x.RIS"))),
             asInt(ReferenceImporter::Format::Ris));
}

void TestReferenceImport::enwGolden() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/golden.enw");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(
        "%A Zhang, San\n"
        "%A 李四\n"
        "%T Deep Learning for Chinese NLP\n"
        "%J Journal of Machine Learning Research\n"
        "%Y 2023\n"
        "%V 12\n"
        "%N 3\n"
        "%P 1-20\n"
        "%D 2023-05-01\n"
        "%X Abstract with {LaTeX}\n"
        "%U https://example.org/paper\n"
        "%K deep learning\n"));
    file.close();

    const ImportResult result = ReferenceImporter::fromFile(path);
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.entries.size(), 1);
    const BibEntry& entry = result.entries.first();
    QCOMPARE(entry.title(), QStringLiteral("Deep Learning for Chinese NLP"));
    QCOMPARE(entry.year(), QStringLiteral("2023"));
    QCOMPARE(entry.get(QStringLiteral("journal")),
             QStringLiteral("Journal of Machine Learning Research"));
    QCOMPARE(entry.get(QStringLiteral("volume")), QStringLiteral("12"));
    QCOMPARE(entry.get(QStringLiteral("number")), QStringLiteral("3"));
    QCOMPARE(entry.get(QStringLiteral("pages")), QStringLiteral("1-20"));
    QCOMPARE(entry.get(QStringLiteral("abstract")), QStringLiteral("Abstract with LaTeX"));
    QCOMPARE(entry.get(QStringLiteral("url")), QStringLiteral("https://example.org/paper"));
    QCOMPARE(entry.authors().size(), 2);
    QVERIFY(entry.authors().at(0) == QStringLiteral("Zhang, San"));
    QVERIFY(entry.authors().at(1) == QStringLiteral("李四"));
    QVERIFY(!entry.key.isEmpty());
    QCOMPARE(entry.source, QStringLiteral("endnote"));
}

void TestReferenceImport::risGolden() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/golden.ris");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(
        "TY  - JOUR\n"
        "AU  - Smith, John A.\n"
        "AU  - Doe, Jane\n"
        "TI  - A Seminal Paper on Graphs\n"
        "JO  - Nature\n"
        "PY  - 2020\n"
        "VL  - 5\n"
        "IS  - 2\n"
        "SP  - 10\n"
        "EP  - 20\n"
        "DO  - 10.1038/s41586-020-0001-9\n"
        "UR  - https://example.org/ris\n"
        "KW  - graphs\n"
        "AB  - Abstract text\n"
        "ER  - \n"));
    file.close();

    const ImportResult result = ReferenceImporter::fromFile(path);
    QVERIFY(result.issues.isEmpty());
    QCOMPARE(result.entries.size(), 1);
    const BibEntry& entry = result.entries.first();
    QCOMPARE(entry.type, QStringLiteral("article"));
    QCOMPARE(entry.title(), QStringLiteral("A Seminal Paper on Graphs"));
    QCOMPARE(entry.year(), QStringLiteral("2020"));
    QCOMPARE(entry.get(QStringLiteral("journal")), QStringLiteral("Nature"));
    QCOMPARE(entry.get(QStringLiteral("volume")), QStringLiteral("5"));
    QCOMPARE(entry.get(QStringLiteral("number")), QStringLiteral("2"));
    QCOMPARE(entry.get(QStringLiteral("pages")), QStringLiteral("10-20"));
    QCOMPARE(entry.doi(), QStringLiteral("10.1038/s41586-020-0001-9"));
    QCOMPARE(entry.get(QStringLiteral("url")), QStringLiteral("https://example.org/ris"));
    QCOMPARE(entry.authors().size(), 2);
    QVERIFY(entry.get(QStringLiteral("keywords")).contains(QStringLiteral("graphs")));
    QCOMPARE(entry.source, QStringLiteral("ris"));
}

void TestReferenceImport::bibGolden() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/golden.bib");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(
        "@article{zhang2023,\n"
        "  author = {张三 and 李四},\n"
        "  title = {{Deep Learning} for Chinese NLP},\n"
        "  journal = {Nature},\n"
        "  year = {2023}\n"
        "}\n"));
    file.close();

    const ImportResult fromPath = ReferenceImporter::fromFile(path);
    const ImportResult fromBytes = ReferenceImporter::fromData(
        "@article{zhang2023, title={T}, year={2023}}\n");
    QVERIFY(fromPath.issues.isEmpty());
    QCOMPARE(fromPath.entries.size(), 1);
    QCOMPARE(fromPath.entries.first().key, QStringLiteral("zhang2023"));
    QCOMPARE(fromPath.entries.first().title(), QStringLiteral("Deep Learning for Chinese NLP"));
    QCOMPARE(fromBytes.entries.size(), 1);
    QCOMPARE(fromBytes.entries.first().key, QStringLiteral("zhang2023"));
}

void TestReferenceImport::badInput() {
    const ImportResult empty = ReferenceImporter::fromData(QByteArray("\n"));
    QVERIFY(empty.entries.isEmpty());
    QVERIFY(!empty.issues.isEmpty());

    const ImportResult unreadable = ReferenceImporter::fromFile(QStringLiteral("./no-such-file.enw"));
    QVERIFY(unreadable.entries.isEmpty());
    QVERIFY(!unreadable.issues.isEmpty());
}

QTEST_MAIN(TestReferenceImport)
#include "test_reference_import.moc"
