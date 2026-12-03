#include <QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextStream>

#include "SubmissionPackager.h"

class TestSubmissionPackager : public QObject {
    Q_OBJECT

private slots:
    void anonymizeReplacesIdentity() {
        const QString source = QStringLiteral(
            "\\documentclass{article}\n\\author{Alice Zhang \\thanks{Funded by X}}\n"
            "\\email{alice@example.com}\n\\affiliation{Secret Lab}\n"
            "\\begin{document}Hello\\end{document}\n");
        const QString out = paper::SubmissionPackager::anonymizeSource(source);
        QVERIFY(out.contains(QStringLiteral("\\author{Anonymous Author(s)}")));
        QVERIFY(!out.contains(QStringLiteral("Alice Zhang")));
        QVERIFY(!out.contains(QStringLiteral("alice@example.com")));
        QVERIFY(!out.contains(QStringLiteral("Secret Lab")));
        QVERIFY(!out.contains(QStringLiteral("Funded by X")));
    }

    void inspectReportsMissingResourcesAndCitation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString source = QStringLiteral(
            "\\documentclass{article}\n\\begin{document}\n"
            "\\input{sections/intro}\n\\includegraphics{figures/result}\n"
            "\\bibliography{refs}\nSee \\cite{missingKey}.\n\\end{document}\n");
        const auto issues = paper::SubmissionPackager::inspect(
            dir.path(), dir.filePath(QStringLiteral("main.tex")), source,
            {QStringLiteral("knownKey")});
        int errors = 0;
        int warnings = 0;
        for (const paper::SubmissionIssue& issue : issues) {
            if (issue.blocking()) ++errors;
            if (issue.severity == QStringLiteral("warning")) ++warnings;
        }
        QCOMPARE(errors, 3);
        QCOMPARE(warnings, 1);
    }

    void buildProducesStoreZipWithMetaFiles() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString mainPath = dir.filePath(QStringLiteral("main.tex"));
        QFile main(mainPath);
        QVERIFY(main.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream(&main) << "\\documentclass{article}\n\\author{Alice}\n"
                              "\\begin{document}\n\\cite{knownKey}\n\\end{document}\n";
        main.close();

        QFile bib(dir.filePath(QStringLiteral("refs.bib")));
        QVERIFY(bib.open(QIODevice::WriteOnly | QIODevice::Text));
        QTextStream(&bib) << "@article{knownKey, title={T}, author={A}, year={2024}}\n";
        bib.close();

        QFile image(dir.filePath(QStringLiteral("figure.png")));
        QVERIFY(image.open(QIODevice::WriteOnly));
        image.write("not-a-real-png");
        image.close();

        const QString zipPath = dir.filePath(QStringLiteral("out/submission.zip"));
        QDir().mkpath(dir.filePath(QStringLiteral("out")));
        paper::SubmissionOptions options;
        options.anonymize = true;
        options.journal = QStringLiteral("Test Journal");
        const auto result = paper::SubmissionPackager::build(
            mainPath, dir.path(), zipPath, QString(), options,
            {QStringLiteral("knownKey")}, {}, QStringLiteral("compile ok"));
        QVERIFY2(result.ok, qPrintable(result.error));
        QVERIFY(QFileInfo::exists(zipPath));
        QVERIFY(result.bytes > 200);
        QVERIFY(result.fileCount >= 5);
        QVERIFY(!result.hasBlockingIssues());

        QFile zip(zipPath);
        QVERIFY(zip.open(QIODevice::ReadOnly));
        const QByteArray bytes = zip.readAll();
        QVERIFY(bytes.startsWith("PK\x03\x04"));
        QVERIFY(bytes.contains("main.tex"));
        QVERIFY(bytes.contains("README_SUBMISSION.txt"));
        QVERIFY(bytes.contains("submission-report.json"));
        QVERIFY(bytes.contains("ANONYMIZATION_NOTE.txt"));
        QVERIFY(bytes.contains("Anonymous Author(s)"));
        QFile::remove(QStringLiteral("v5_submission_test.zip"));
        QVERIFY(QFile::copy(zipPath, QStringLiteral("v5_submission_test.zip")));
    }
};

QTEST_MAIN(TestSubmissionPackager)
#include "test_v5_submission.moc"
