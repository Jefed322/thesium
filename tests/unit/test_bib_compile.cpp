#include <QtTest/QtTest>

#include "CompileSession.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace paper;

class TestBibCompile : public QObject {
    Q_OBJECT

private slots:
    void legacyPreambleKeepsPlainnat();
    void styledBblReplacesBibliography();
    void authorDateUsesAuthoryear();
    void mirrorsReferencedFigures();
};

void TestBibCompile::legacyPreambleKeepsPlainnat() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto result = prepareCompile(QStringLiteral("正文。"),
                                       QStringLiteral("@article{x,title={T}}"),
                                       dir.path());
    QVERIFY(result.ok);
    QFile f(result.texPath);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString tex = QString::fromUtf8(f.readAll());
    QVERIFY(tex.contains(QStringLiteral("\\bibliographystyle{plainnat}")));
    QVERIFY(tex.contains(QStringLiteral("\\bibliography{references}")));
}

void TestBibCompile::styledBblReplacesBibliography() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString bbl = QStringLiteral("\\begin{thebibliography}{99}\n"
                                       "\\bibitem{k} Author. Title.\n"
                                       "\\end{thebibliography}");
    const auto result = prepareCompile(QStringLiteral("正文。"),
                                       QStringLiteral(""), dir.path(), bbl,
                                       QStringLiteral("gbt7714-2015-numeric"));
    QVERIFY(result.ok);
    QFile f(result.texPath);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString tex = QString::fromUtf8(f.readAll());
    QVERIFY(!tex.contains(QStringLiteral("\\bibliographystyle{plainnat}")));
    QVERIFY(!tex.contains(QStringLiteral("\\bibliography{references}")));
    QVERIFY(tex.contains(QStringLiteral("\\bibitem{k}")));
    QVERIFY(tex.contains(QStringLiteral("\\usepackage[numbers]{natbib}")));
}

void TestBibCompile::authorDateUsesAuthoryear() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto result = prepareCompile(QStringLiteral("正文。"), QStringLiteral(""),
                                       dir.path(), QStringLiteral("\\begin{thebibliography}{99}\\end{thebibliography}"),
                                       QStringLiteral("apa7"));
    QVERIFY(result.ok);
    QFile f(result.texPath);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(f.readAll()).contains(
        QStringLiteral("\\usepackage[authoryear]{natbib}")));
}

void TestBibCompile::mirrorsReferencedFigures() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString sourceDir = root.filePath(QStringLiteral("project"));
    const QString workDir = root.filePath(QStringLiteral("build"));
    QVERIFY(QDir().mkpath(sourceDir + QStringLiteral("/figures")));
    QFile image(sourceDir + QStringLiteral("/figures/fig1.pdf"));
    QVERIFY(image.open(QIODevice::WriteOnly));
    image.write("%PDF-1.4\n");
    image.close();

    const QString source = QStringLiteral(
        "\\documentclass{article}\n\\begin{document}\n"
        "\\includegraphics[width=0.8\\linewidth]{figures/fig1.pdf}\n"
        "\\end{document}\n");
    const auto result = prepareCompile(source, QString(), workDir, QString(), QString(), sourceDir);
    QVERIFY(result.ok);
    QVERIFY(QFileInfo::exists(workDir + QStringLiteral("/figures/fig1.pdf")));
    QVERIFY(QFileInfo(workDir + QStringLiteral("/figures/fig1.pdf")).size() > 0);
}

QTEST_MAIN(TestBibCompile)
#include "test_bib_compile.moc"
