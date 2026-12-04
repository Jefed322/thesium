#include <QtTest>
#include <QTemporaryDir>
#include <QFile>

#include "PdfTextIndex.h"
#include "FullTextLocator.h"
#include "SearchAdapter.h"
#include "BibEntry.h"

using namespace PaperStudio::Bib;

class TestPdfFulltext : public QObject {
    Q_OBJECT
private slots:
    void doiFromText();
    void doiFromPdfFile();
    void folderImport();
    void normalizedRecordPdfUrl();
    void fullTextCandidateLocal();
};

void TestPdfFulltext::doiFromText() {
    const QString text = QStringLiteral(
        "Title: A Test Paper\nDOI: 10.1038/s41592-021-01111-x.\n"
        "Reference: see 10.1000/another.paper, 2020.");
    const QStringList dois = extractDoiFromText(text);
    QVERIFY(dois.contains(QStringLiteral("10.1038/s41592-021-01111-x")));
    QVERIFY(dois.contains(QStringLiteral("10.1000/another.paper")));
}

void TestPdfFulltext::doiFromPdfFile() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("paper.pdf"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("%PDF-1.4\n/trailer <</Info (doi:10.1234/test.2020)>>\n");
    f.close();

    QString error;
    const QStringList dois = extractDoiFromPdf(path, &error);
    QVERIFY(error.isEmpty());
    QVERIFY(dois.contains(QStringLiteral("10.1234/test.2020")));
}

void TestPdfFulltext::folderImport() {
    QTemporaryDir dir;
    QFile f1(dir.filePath(QStringLiteral("paper_one.pdf")));
    QVERIFY(f1.open(QIODevice::WriteOnly));
    f1.write("%PDF-1.4 DOI:10.5555/folder.test\n");
    f1.close();
    QFile f2(dir.filePath(QStringLiteral("no_doi.pdf")));
    QVERIFY(f2.open(QIODevice::WriteOnly));
    f2.write("%PDF-1.4 no metadata here\n");
    f2.close();

    const PdfImportOutcome outcome = importPdfFolder(dir.path());
    QCOMPARE(outcome.entries.size(), 1);
    QCOMPARE(outcome.unresolved.size(), 1);
    QCOMPARE(outcome.entries.first().get(QStringLiteral("doi")),
             QStringLiteral("10.5555/folder.test"));
    QVERIFY(!outcome.entries.first().pdfPath.isEmpty());
}

void TestPdfFulltext::normalizedRecordPdfUrl() {
    NormalizedRecord r;
    r.title = QStringLiteral("Open Access Paper");
    r.pdfUrl = QStringLiteral("https://arxiv.org/pdf/2101.00001.pdf");
    const QJsonObject json = r.toJson();
    const NormalizedRecord restored = NormalizedRecord::fromJson(json);
    QCOMPARE(restored.pdfUrl, r.pdfUrl);

    const BibEntry e = r.toBibEntry(QStringLiteral("open2021"));
    QCOMPARE(e.get(QStringLiteral("pdfUrl")), r.pdfUrl);
}

void TestPdfFulltext::fullTextCandidateLocal() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("local.pdf"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("%PDF-1.4\n");
    f.close();

    BibEntry e;
    e.fields.insert(QStringLiteral("title"), QStringLiteral("Local Paper"));
    e.pdfPath = path;
    FullTextLocator locator(dir.path());
    // 离线环境：传一个不匹配的源列表，确保只返回本地 PDF 候选，不发起网络请求
    const QList<FullTextCandidate> candidates = locator.find(e, QStringList{QStringLiteral("none")});
    QVERIFY(!candidates.isEmpty());
    QVERIFY(candidates.first().url.startsWith(QStringLiteral("file:")));
}

QTEST_MAIN(TestPdfFulltext)
#include "test_pdf_fulltext.moc"
