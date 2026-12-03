#include <QtTest/QtTest>

#include "MathAst.h"

using namespace paper;

namespace {
bool roundtrips(const QString& latex) {
    return toLatex(parse(latex)) == latex;
}
} // namespace

class TestMathRoundtrip : public QObject {
    Q_OBJECT

private slots:
    void fraction();
    void sqrt();
    void scripts();
    void matrix();
    void fence();
    void accents();
    void unknownToken();
    void combined();
};

void TestMathRoundtrip::fraction() {
    const MathNode n = parse(QStringLiteral("\\frac{a}{b}"));
    QCOMPARE(n.children.size(), 2);
    QVERIFY(roundtrips(QStringLiteral("\\frac{a}{b}")));
    QVERIFY(roundtrips(QStringLiteral("\\dfrac{1}{2}")));
    QVERIFY(roundtrips(QStringLiteral("\\tfrac{x+y}{z}")));
}

void TestMathRoundtrip::sqrt() {
    const MathNode n = parse(QStringLiteral("\\sqrt[3]{x}"));
    QCOMPARE(n.children.size(), 2);
    QVERIFY(roundtrips(QStringLiteral("\\sqrt{x}")));
    QVERIFY(roundtrips(QStringLiteral("\\sqrt[3]{x}")));
    QVERIFY(roundtrips(QStringLiteral("\\sqrt[n]{a+b}")));
}

void TestMathRoundtrip::scripts() {
    QCOMPARE(parse(QStringLiteral("x^2")).children.at(0).type, MathNodeType::Superscript);
    QCOMPARE(parse(QStringLiteral("x_i")).children.at(0).type, MathNodeType::Subscript);
    QVERIFY(roundtrips(QStringLiteral("x^2")));
    QVERIFY(roundtrips(QStringLiteral("x_i")));
    QVERIFY(roundtrips(QStringLiteral("x^{12}")));
    QVERIFY(roundtrips(QStringLiteral("E=mc^2")));
    QVERIFY(roundtrips(QStringLiteral("x_i^2")));
}

void TestMathRoundtrip::matrix() {
    const MathNode n = parse(QStringLiteral("\\begin{matrix}a & b \\\\ c & d \\end{matrix}"));
    QCOMPARE(n.children.size(), 7);
    QVERIFY(roundtrips(QStringLiteral("\\begin{matrix}a & b \\\\ c & d \\end{matrix}")));
    QVERIFY(roundtrips(QStringLiteral(
        "\\begin{pmatrix}\\frac{1}{2} & x^2 \\\\ \\sqrt{y} & \\bar{z}\\end{pmatrix}")));
}

void TestMathRoundtrip::fence() {
    const MathNode n = parse(QStringLiteral("\\left( x \\right)"));
    QCOMPARE(n.children.size(), 1);
    QCOMPARE(n.leftDelim, QStringLiteral("("));
    QCOMPARE(n.rightDelim, QStringLiteral(")"));
    QVERIFY(roundtrips(QStringLiteral("\\left( x \\right)")));
    QVERIFY(roundtrips(QStringLiteral("\\left[ \\frac{a}{b} \\right]")));
}

void TestMathRoundtrip::accents() {
    QCOMPARE(parse(QStringLiteral("\\hat{x}")).children.at(0).type, MathNodeType::Accent);
    QVERIFY(roundtrips(QStringLiteral("\\hat{x}")));
    QVERIFY(roundtrips(QStringLiteral("\\bar{z}")));
    QVERIFY(roundtrips(QStringLiteral("\\widehat{xy}")));
}

void TestMathRoundtrip::unknownToken() {
    const MathNode n = parse(QStringLiteral("\\unknown{a}"));
    QCOMPARE(n.children.at(0).type, MathNodeType::Token);
    QVERIFY(roundtrips(QStringLiteral("\\unknown{a}")));
    QVERIFY(roundtrips(QStringLiteral("\\alpha")));
    QVERIFY(roundtrips(QStringLiteral("\\cite{key}")));
}

void TestMathRoundtrip::combined() {
    QVERIFY(roundtrips(QStringLiteral("\\frac{\\sqrt{x}}{\\hat{y}} + x_i^2")));
    QVERIFY(roundtrips(QStringLiteral("\\left( \\begin{matrix}a & b \\end{matrix} \\right)")));
}

QTEST_GUILESS_MAIN(TestMathRoundtrip)
#include "test_math_roundtrip.moc"
