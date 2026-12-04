#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

#include "CompileSession.h"
#include "UnicodeMathNormalizer.h"

using namespace paper;

class TestCompileCompletion : public QObject {
    Q_OBJECT

private slots:
    void unicodeSymbolsArePreparedForLatex();
    void placeholderBibliographyIsRemovedWithoutShiftingLines();
};

void TestCompileCompletion::unicodeSymbolsArePreparedForLatex() {
    const QString source = QStringLiteral(
        "但 α多样性，βNTI 与 ≥ 阈值；x′ 和 x₅；a∣b；不可见\u200B字符。\n"
        "$α+β$ 与 % 注释里的 α 不应转换。\n");
    const UnicodeMathNormalizer::Result result = UnicodeMathNormalizer::normalize(source);

    QVERIFY(result.text.contains(QStringLiteral("$\\alpha$多样性")));
    QVERIFY(result.text.contains(QStringLiteral("$\\beta$NTI")));
    QVERIFY(result.text.contains(QStringLiteral("$\\geq$")));
    QVERIFY(result.text.contains(QStringLiteral("$^\\prime$")));
    QVERIFY(result.text.contains(QStringLiteral("$_5$")));
    QVERIFY(result.text.contains(QStringLiteral("$\\mid$")));
    QVERIFY(!result.text.contains(QChar(0x200B)));
    QVERIFY(result.text.contains(QStringLiteral("$\\alpha+\\beta$")));
    QVERIFY(result.text.contains(QStringLiteral("% 注释里的 α")));
    QVERIFY(result.replacements >= 7);
}

void TestCompileCompletion::placeholderBibliographyIsRemovedWithoutShiftingLines() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString source = QStringLiteral(
        "\\documentclass{ctexart}\n"
        "\\begin{document}\n"
        "前文引用 \\cite{ecma2016ooxml}。\n"
        "\\begin{thebibliography}{9}\n"
        "\\bibitem{ref1} 作者. 占位条目[J]. 期刊, 2025.\n"
        "\\bibitem{ref2} 作者. 占位图书[M]. 出版社, 2024.\n"
        "\\end{thebibliography}\n"
        "\\bibliography{references}\n"
        "\\end{document}\n");
    const QString bib = QStringLiteral(
        "@techreport{ecma2016ooxml,\n"
        "  title = {Office Open XML},\n"
        "  author = {ECMA},\n"
        "  year = {2016}\n"
        "}\n");

    const CompileSessionResult session = prepareCompile(source, bib, dir.path());
    QVERIFY2(session.ok, qPrintable(session.error));
    QVERIFY(!session.bibliographyFixes.isEmpty());

    QFile texFile(session.texPath);
    QVERIFY(texFile.open(QIODevice::ReadOnly));
    const QString tex = QString::fromUtf8(texFile.readAll());
    QVERIFY(!tex.contains(QStringLiteral("thebibliography")));
    QVERIFY(tex.contains(QStringLiteral("\\cite{ecma2016ooxml}")));

    const int citeLine = tex.left(tex.indexOf(QStringLiteral("\\cite{ecma2016ooxml}")))
                             .count(QLatin1Char('\n')) + 1;
    QCOMPARE(citeLine, 3); // 占位块被等长空行替换，不破坏源码行号

    QFile bibFile(session.bibPath);
    QVERIFY(bibFile.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(bibFile.readAll()).contains(QStringLiteral("ecma2016ooxml")));
}

QTEST_MAIN(TestCompileCompletion)
#include "test_compile_completion.moc"
