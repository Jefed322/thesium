#include <QtTest>

#include <QColor>
#include <QFont>

#include "FormatPainter.h"

using namespace paper;

class TestFormatPainter : public QObject {
    Q_OBJECT

private slots:
    void captureApplyAndReturnToIdle();
    void keepAfterApply();
    void escapeCancels();
    void doubleClickKeeps();
};

static QTextCharFormat sampleCharFormat() {
    QTextCharFormat format;
    format.setFontWeight(QFont::Bold);
    format.setFontItalic(true);
    format.setFontPointSize(14.0);
    format.setForeground(QColor(QStringLiteral("#336699")));
    return format;
}

void TestFormatPainter::captureApplyAndReturnToIdle() {
    QTextCharFormat sourceChar = sampleCharFormat();
    QTextBlockFormat sourceBlock;
    sourceBlock.setAlignment(Qt::AlignCenter);

    FormatPainter painter;
    QVERIFY(!painter.hasCapture());
    QVERIFY(painter.state() == FormatPainter::State::Idle);

    painter.capture(sourceChar, sourceBlock);
    QVERIFY(painter.hasCapture());
    QVERIFY(painter.state() == FormatPainter::State::Idle);

    painter.arm();
    QVERIFY(painter.state() == FormatPainter::State::Armed);

    QTextCharFormat outChar;
    QTextBlockFormat outBlock;
    QVERIFY(painter.apply(outChar, outBlock));
    QCOMPARE(outChar.fontWeight(), QFont::Bold);
    QVERIFY(outChar.fontItalic());
    QCOMPARE(outChar.fontPointSize(), 14.0);
    QVERIFY(outBlock.alignment() & Qt::AlignCenter);

    QVERIFY(painter.state() == FormatPainter::State::Idle);
    QVERIFY(!painter.apply(outChar, outBlock));
}

void TestFormatPainter::keepAfterApply() {
    FormatPainter painter;
    painter.capture(sampleCharFormat(), QTextBlockFormat());
    painter.setKeepAfterApply(true);
    painter.arm();

    QTextCharFormat outChar;
    QTextBlockFormat outBlock;
    QVERIFY(painter.apply(outChar, outBlock));
    QVERIFY(painter.state() == FormatPainter::State::Armed);
    QVERIFY(painter.apply(outChar, outBlock));
    QVERIFY(painter.state() == FormatPainter::State::Armed);

    painter.setKeepAfterApply(false);
    QVERIFY(painter.apply(outChar, outBlock));
    QVERIFY(painter.state() == FormatPainter::State::Idle);
}

void TestFormatPainter::escapeCancels() {
    FormatPainter painter;
    painter.capture(sampleCharFormat(), QTextBlockFormat());
    painter.arm();
    painter.onEscape();

    QVERIFY(painter.state() == FormatPainter::State::Idle);
    QTextCharFormat outChar;
    QTextBlockFormat outBlock;
    QVERIFY(!painter.apply(outChar, outBlock));
}

void TestFormatPainter::doubleClickKeeps() {
    FormatPainter painter;
    painter.capture(sampleCharFormat(), QTextBlockFormat());
    painter.armKeep();

    QVERIFY(painter.keepAfterApply());
    QVERIFY(painter.state() == FormatPainter::State::Armed);

    QTextCharFormat outChar;
    QTextBlockFormat outBlock;
    QVERIFY(painter.apply(outChar, outBlock));
    QVERIFY(painter.state() == FormatPainter::State::Armed);
}

QTEST_MAIN(TestFormatPainter)
#include "test_format_painter.moc"
