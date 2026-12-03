#include <QtTest>

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFormat>

#include "PageLayoutEngine.h"

using namespace paper;

class TestPagedLayout : public QObject {
    Q_OBJECT

private slots:
    void multiPageSlicesAreContinuous();
    void pageRectsAndBands();
    void explicitBreakStartsNewPage();
};

static void fillDocument(QTextDocument* doc, int blockCount) {
    QTextCursor cursor(doc);
    cursor.movePosition(QTextCursor::End);
    for (int i = 0; i < blockCount; ++i) {
        QTextBlockFormat blockFormat;
        blockFormat.setBottomMargin(14.0);
        if (i == 0) {
            cursor.setBlockFormat(blockFormat);
        } else {
            cursor.insertBlock(blockFormat);
        }
        cursor.insertText(QStringLiteral("line %1 ").arg(i) +
                          QString(30, QLatin1Char('x')));
    }
}

void TestPagedLayout::multiPageSlicesAreContinuous() {
    QTextDocument doc;
    doc.setDocumentMargin(0.0);
    doc.setTextWidth(360.0);
    fillDocument(&doc, 48);

    PageLayoutParams params;
    params.pageHeightMm = 60.0;   // 小纸面，确保产生多页
    params.topMarginCm = 1.0;
    params.bottomMarginCm = 1.0;
    params.headerCm = 0.5;
    params.footerCm = 0.5;

    PageLayoutEngine engine(&doc, params);
    const QVector<PageSlice> slices = engine.paginate();
    QVERIFY(slices.size() > 1);

    int docBlocks = 0;
    for (QTextBlock block = doc.firstBlock(); block.isValid();
         block = block.next()) {
        ++docBlocks;
    }

    QCOMPARE(slices.first().firstBlock, 0);
    QCOMPARE(slices.last().lastBlock, docBlocks - 1);
    for (int i = 0; i < slices.size(); ++i) {
        QCOMPARE(slices.at(i).pageIndex, i);
        QVERIFY(slices.at(i).lastBlock >= slices.at(i).firstBlock);
        if (i > 0) {
            QCOMPARE(slices.at(i).firstBlock, slices.at(i - 1).lastBlock + 1);
            QVERIFY(slices.at(i).yOffset >= slices.at(i - 1).yOffset);
        }
    }
    QCOMPARE(engine.pageCount(), slices.size());
    engine.refresh();
    QCOMPARE(engine.pageCount(), slices.size());
}

void TestPagedLayout::pageRectsAndBands() {
    QTextDocument doc;
    doc.setDocumentMargin(0.0);
    doc.setTextWidth(400.0);
    fillDocument(&doc, 4);

    PageLayoutEngine engine(&doc);
    QCOMPARE(engine.params().pageWidthMm, 210.0);
    QCOMPARE(engine.params().pageHeightMm, 297.0);

    const QRectF page0 = engine.pageRectFor(0);
    const QRectF page1 = engine.pageRectFor(1);
    QVERIFY(qAbs(page0.width() - engine.mmToPx(210.0)) < 0.01);
    QVERIFY(qAbs(page0.height() - engine.mmToPx(297.0)) < 0.01);
    QVERIFY(qAbs(page1.top() - page0.bottom()) < 0.01);

    const QRectF content = engine.contentRectFor(0);
    QVERIFY(content.isValid());
    QVERIFY(content.left() > page0.left());
    QVERIFY(content.right() < page0.right());
    QVERIFY(content.top() > page0.top());
    QVERIFY(content.bottom() < page0.bottom());

    QVERIFY(engine.headerRect(0).bottom() <= content.top() + 0.01);
    QVERIFY(engine.footerRect(0).top() >= content.bottom() - 0.01);
}

void TestPagedLayout::explicitBreakStartsNewPage() {
    QTextDocument doc;
    doc.setDocumentMargin(0.0);
    doc.setTextWidth(400.0);
    fillDocument(&doc, 5);

    QTextBlock third = doc.firstBlock().next().next();
    QVERIFY(third.isValid());
    QTextCursor cursor(third);
    QTextBlockFormat format = third.blockFormat();
    format.setProperty(QTextFormat::PageBreakPolicy,
                       int(QTextFormat::PageBreak_AlwaysBefore));
    cursor.setBlockFormat(format);

    PageLayoutEngine engine(&doc);  // A4 纸，靠强制分页符切页
    const QVector<PageSlice> slices = engine.paginate();
    QVERIFY(slices.size() >= 2);
    QCOMPARE(slices.at(1).firstBlock, 2);
}

QTEST_MAIN(TestPagedLayout)
#include "test_paged_layout.moc"
