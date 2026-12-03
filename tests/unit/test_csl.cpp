#include "../../src/bibliography/csl/CslBblGenerator.h"
#include "../../src/bibliography/csl/CslEngine.h"
#include "../../src/bibliography/csl/CslJsonMapper.h"
#include "../../src/bibliography/csl/CslStyleRepository.h"

#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

using namespace PaperStudio::Bib;
using namespace PaperStudio::Bib::csl;

class TestCsl : public QObject {
    Q_OBJECT

private slots:
    void mapperFields();
    void bblGeneration();
    void styleRepository();
    void pandocUnavailable();
    void jsBackendWithoutMacro();
};

void TestCsl::mapperFields() {
    BibEntry entry;
    entry.type = QStringLiteral("article");
    entry.key = QStringLiteral("doe2023");
    entry.fields.insert(QStringLiteral("title"), QStringLiteral("{Deep Learning} for NLP"));
    entry.fields.insert(QStringLiteral("author"),
                        QStringLiteral("Doe, Jane and 张三 and et al."));
    entry.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of NLP"));
    entry.fields.insert(QStringLiteral("year"), QStringLiteral("2023"));
    entry.fields.insert(QStringLiteral("volume"), QStringLiteral("7"));
    entry.fields.insert(QStringLiteral("number"), QStringLiteral("2"));
    entry.fields.insert(QStringLiteral("pages"), QStringLiteral("10-20"));
    entry.fields.insert(QStringLiteral("doi"), QStringLiteral("10.1000/example"));
    entry.fields.insert(QStringLiteral("url"), QStringLiteral("https://example.org/p"));

    const QJsonObject json = CslJsonMapper::toJson(entry);
    QCOMPARE(json.value(QStringLiteral("id")).toString(), QStringLiteral("doe2023"));
    QCOMPARE(json.value(QStringLiteral("type")).toString(), QStringLiteral("article-journal"));
    QCOMPARE(json.value(QStringLiteral("title")).toString(), QStringLiteral("Deep Learning for NLP"));

    const QJsonArray authors = json.value(QStringLiteral("author")).toArray();
    QCOMPARE(authors.size(), 3);
    QCOMPARE(authors.at(0).toObject().value(QStringLiteral("family")).toString(),
             QStringLiteral("Doe"));
    QCOMPARE(authors.at(0).toObject().value(QStringLiteral("given")).toString(),
             QStringLiteral("Jane"));
    QCOMPARE(authors.at(1).toObject().value(QStringLiteral("literal")).toString(),
             QStringLiteral("张三"));
    QCOMPARE(authors.at(2).toObject().value(QStringLiteral("literal")).toString(),
             QStringLiteral("et-al"));

    const QJsonObject issued = json.value(QStringLiteral("issued")).toObject();
    const QJsonArray parts = issued.value(QStringLiteral("date-parts")).toArray().at(0).toArray();
    QCOMPARE(parts.at(0).toInt(), 2023);
    QCOMPARE(json.value(QStringLiteral("container-title")).toString(),
             QStringLiteral("Journal of NLP"));
    QCOMPARE(json.value(QStringLiteral("volume")).toString(), QStringLiteral("7"));
    QCOMPARE(json.value(QStringLiteral("issue")).toString(), QStringLiteral("2"));
    QCOMPARE(json.value(QStringLiteral("page")).toString(), QStringLiteral("10-20"));
    QCOMPARE(json.value(QStringLiteral("DOI")).toString(), QStringLiteral("10.1000/example"));
    QCOMPARE(json.value(QStringLiteral("URL")).toString(), QStringLiteral("https://example.org/p"));

    const BibEntry back = CslJsonMapper::fromJson(json);
    QCOMPARE(back.key, QStringLiteral("doe2023"));
    QCOMPARE(back.type, QStringLiteral("article"));
    QCOMPARE(back.year(), QStringLiteral("2023"));
    QCOMPARE(back.get(QStringLiteral("journal")), QStringLiteral("Journal of NLP"));
    QCOMPARE(back.get(QStringLiteral("number")), QStringLiteral("2"));
    QVERIFY(back.get(QStringLiteral("author")).contains(QStringLiteral("Doe, Jane")));
    QVERIFY(back.get(QStringLiteral("author")).contains(QStringLiteral("张三")));
    QVERIFY(back.get(QStringLiteral("author")).contains(QStringLiteral("et al.")));
}

void TestCsl::bblGeneration() {
    CslRenderResult result;
    result.ok = true;
    result.citationKeys = QStringList{QStringLiteral("smith2020"), QStringLiteral("li2024")};
    result.bibliographyBbl = QStringLiteral(
        "References\n\n"
        "[1] Smith, J. A & Sons. Title with 100% & a_b.\n\n"
        "[2] Li, S. Second title.\n");

    const QString bbl = CslBblGenerator::generate(result);
    QVERIFY(bbl.startsWith(QStringLiteral("\\begin{thebibliography}{99}")));
    QVERIFY(bbl.endsWith(QStringLiteral("\\end{thebibliography}")));
    QVERIFY(bbl.contains(QStringLiteral("\\bibitem{smith2020}")));
    QVERIFY(bbl.contains(QStringLiteral("\\bibitem{li2024}")));
    QVERIFY(bbl.contains(QStringLiteral("\\&")));
    QVERIFY(bbl.contains(QStringLiteral("\\%")));
    QVERIFY(bbl.contains(QStringLiteral("\\_")));
    QCOMPARE(bbl.count(QStringLiteral("\\bibitem{")), 2);
    QVERIFY(bbl.indexOf(QStringLiteral("\\bibitem{smith2020}")) <
            bbl.indexOf(QStringLiteral("\\bibitem{li2024}")));

    const QStringList keys = CslBblGenerator::sanitizeKeys(
        QStringList{QStringLiteral("a b"), QStringLiteral("x.y")});
    QCOMPARE(keys.at(0), QStringLiteral("a_b"));
    QCOMPARE(keys.at(1), QStringLiteral("x_y"));
}

void TestCsl::styleRepository() {
    CslStyleRepository repository;
    QCOMPARE(repository.styles().size(), 5);
    QVERIFY(repository.contains(QStringLiteral("gbt7714-2015-numeric")));
    QVERIFY(repository.contains(QStringLiteral("apa7")));
    QVERIFY(repository.contains(QStringLiteral("mla9")));
    QVERIFY(repository.contains(QStringLiteral("chicago")));
    QVERIFY(repository.contains(QStringLiteral("ieee")));
    QCOMPARE(repository.style(QStringLiteral("ieee")).type, QStringLiteral("numeric"));
    QCOMPARE(repository.style(QStringLiteral("apa7")).type, QStringLiteral("author-date"));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.path() + QStringLiteral("/external.csl");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(
        "<style id=\"custom-numeric\" class=\"in-text\">"
        "<info><title>Custom Numeric</title><summary>Local test style.</summary></info>"
        "</style>\n"));
    file.close();

    const QPair<bool, QString> loaded = repository.loadExternal(path);
    QVERIFY2(loaded.first, qPrintable(loaded.second));
    QVERIFY(repository.contains(QStringLiteral("custom-numeric")));
    QCOMPARE(repository.style(QStringLiteral("custom-numeric")).type,
             QStringLiteral("numeric"));
    QVERIFY(!repository.cslPath(QStringLiteral("custom-numeric")).isEmpty());

    const QPair<bool, QString> missing = repository.loadExternal(
        dir.path() + QStringLiteral("/missing.csl"));
    QVERIFY(!missing.first);
    QVERIFY(!missing.second.isEmpty());
    QVERIFY(!repository.lastError().isEmpty());
}

void TestCsl::pandocUnavailable() {
    const QString bogus = QStringLiteral("./definitely-not-a-pandoc-binary-9f3a");
    QVERIFY(!CslEngine::isPandocAvailable(bogus));

    CslEngine engine(bogus);
    CslEngine::RenderRequest request;
    request.styleId = QStringLiteral("ieee");
    QJsonObject item;
    item.insert(QStringLiteral("id"), QStringLiteral("doe2023"));
    item.insert(QStringLiteral("type"), QStringLiteral("article-journal"));
    item.insert(QStringLiteral("title"), QStringLiteral("Test"));
    request.items.append(item);
    request.citations.append(QStringLiteral("doe2023"));

    CslRenderResult rendered;
    bool finished = false;
    connect(&engine, &CslEngine::renderFinished, &engine,
            [&](const CslRenderResult& result) {
                rendered = result;
                finished = true;
            });
    engine.renderAsync(request);
    QVERIFY(finished);
    QVERIFY(!rendered.ok);
    QVERIFY(rendered.error.contains(QStringLiteral("pandoc")));
    QVERIFY(!engine.lastError().isEmpty());
    QVERIFY(!engine.isRendering());
}

void TestCsl::jsBackendWithoutMacro() {
    CslJsBackend backend;
    QVERIFY(!backend.available());
    QVERIFY(!backend.lastError().isEmpty());
    CslEngine::RenderRequest request;
    const CslRenderResult result = backend.render(request);
    QVERIFY(!result.ok);
    QVERIFY(!result.error.isEmpty());
}

QTEST_MAIN(TestCsl)
#include "test_csl.moc"
