#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "CompileSession.h"
#include "CitationService.h"
#include "LocalLibrary.h"
#include "BibParser.h"

using namespace PaperStudio::Bib;

class TestMvp : public QObject {
    Q_OBJECT

private slots:
    void prepareFragmentAddsBibliography();
    void prepareFullDocumentKeepsStructure();
    void prepareUnwrapsDocumentEnvironment();
    void citationInsertAndHealth();
};

static QString readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

void TestMvp::prepareFragmentAddsBibliography() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const paper::CompileSessionResult r = paper::prepareCompile(
        QStringLiteral("正文 \\cite{zhang2023}\n第二行\n"),
        QStringLiteral("@article{zhang2023, title={综述}, year={2023}}"),
        dir.path());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.lineOffset, 7);
    QVERIFY(QFile::exists(r.texPath));
    QVERIFY(QFile::exists(r.bibPath));

    const QString tex = readFile(r.texPath);
    QVERIFY(tex.contains(QStringLiteral("\\documentclass[UTF8,a4paper]{ctexart}")));
    QVERIFY(tex.contains(QStringLiteral("正文 \\cite{zhang2023}")));
    const int bib = tex.indexOf(QStringLiteral("\\bibliography{references}"));
    const int end = tex.indexOf(QStringLiteral("\\end{document}"));
    QVERIFY(bib > 0 && end > bib);
    QVERIFY(readFile(r.bibPath).contains(QStringLiteral("zhang2023")));
}

void TestMvp::prepareFullDocumentKeepsStructure() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString source =
        QStringLiteral("\\documentclass{article}\n\\begin{document}\nHello\n\\end{document}\n");
    const paper::CompileSessionResult r = paper::prepareCompile(source, QString(), dir.path());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.lineOffset, 0);

    const QString tex = readFile(r.texPath);
    QVERIFY(!tex.contains(QStringLiteral("ctexart")));
    const int bib = tex.indexOf(QStringLiteral("\\bibliography{references}"));
    const int end = tex.indexOf(QStringLiteral("\\end{document}"));
    QVERIFY(bib > 0 && end > bib);
}

void TestMvp::prepareUnwrapsDocumentEnvironment() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const paper::CompileSessionResult r = paper::prepareCompile(
        QStringLiteral("\\begin{document}\n带环境正文\n\\end{document}\n"),
        QString(), dir.path());
    QVERIFY2(r.ok, qPrintable(r.error));
    const QString tex = readFile(r.texPath);
    QCOMPARE(tex.count(QStringLiteral("\\begin{document}")), 1);
    QCOMPARE(tex.count(QStringLiteral("\\end{document}")), 1);
    QVERIFY(tex.contains(QStringLiteral("带环境正文")));
}

void TestMvp::citationInsertAndHealth() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString bibPath = QDir(dir.path()).absoluteFilePath(QStringLiteral("library.bib"));

    BibEntry e;
    e.type = QStringLiteral("article");
    e.key = QStringLiteral("k2024");
    e.fields.insert(QStringLiteral("title"), QStringLiteral("实验方法"));
    e.fields.insert(QStringLiteral("year"), QStringLiteral("2024"));
    LocalLibrary lib(bibPath);
    lib.add(e, false);
    lib.save();

    LocalLibrary reloaded(bibPath);
    reloaded.load();

    // 光标位于既有 cite 内部 → 合并 key；旧 key 被标记为断链。
    QString source = QStringLiteral("前 \\cite{old} 后");
    const int inside = source.indexOf(QStringLiteral("old")) + 1;
    const QPair<QString, int> merged = CitationService::insertCitation(source, inside, {QStringLiteral("k2024")});
    QVERIFY(merged.first.contains(QStringLiteral("\\cite{old,k2024}")));
    HealthReport report = CitationService::checkHealth(merged.first, reloaded);
    QVERIFY(report.missing.contains(QStringLiteral("old")));
    QVERIFY(!report.missing.contains(QStringLiteral("k2024")));

    // 插入已入库的 key → 健康报告通过（使用干净正文，避免旧断链 key 干扰）。
    const QString clean = QStringLiteral("前 后");
    const QPair<QString, int> inserted = CitationService::insertCitation(
        clean, 1, {QStringLiteral("k2024")});
    report = CitationService::checkHealth(inserted.first, reloaded);
    QVERIFY(report.ok());
    QCOMPARE(report.occurrences.size(), 1);
}

QTEST_MAIN(TestMvp)
#include "test_mvp.moc"
