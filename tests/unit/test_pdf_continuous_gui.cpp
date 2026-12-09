#include <QtTest>
#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QPdfWriter>
#include <QPainter>
#include <QLabel>
#include <QScrollBar>
#include <QSignalSpy>

#include <qpdfdocument.h>

#include "PdfPreview.h"
#include "PdfPageWidget.h"

class TestPdfContinuousGui : public QObject {
    Q_OBJECT

private slots:
    void generatesContinuousPagesAndNavigates();
    void rendersAtDevicePixelRatio();
    void reloadReturnsToFirstPage();
    void pageLabelMatchesVisiblePageAfterGoto();
    void firstPreviewPageShowsFirstPdfPage();
    void pageWidgetUsesZeroBasedDocumentIndex();
};

static QColor samplePageColor(paper::PdfPageWidget* page) {
    if (!page) return QColor();
    const QImage img = page->grab().toImage();
    if (img.isNull()) return QColor();
    // 取页面中部，避开页边距与文字；整页背景色足以区分第 1/2 页。
    return img.pixelColor(img.width() / 2, img.height() / 2);
}

static QString makeTwoColorPdf(const QString& path) {
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(96);
    {
        QPainter p(&writer);
        p.fillRect(QRect(0, 0, 2000, 3000), QColor(QStringLiteral("#D93025")));  // 第 1 页红
        writer.newPage();
        p.fillRect(QRect(0, 0, 2000, 3000), QColor(QStringLiteral("#1A73E8")));  // 第 2 页蓝
    }
    return path;
}

static QString makeThreePagePdf(const QString& path) {
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(96);
    {
        QPainter p(&writer);
        for (int i = 0; i < 3; ++i) {
            // 画图形而非文字，避免离屏环境无字体时 drawText 崩溃。
            p.fillRect(QRect(60, 80 + i * 10, 200, 8), QColor(QStringLiteral("#2563EB")));
            if (i < 2) writer.newPage();
        }
    }
    return path;
}

void TestPdfContinuousGui::generatesContinuousPagesAndNavigates() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeThreePagePdf(dir.filePath(QStringLiteral("three.pdf")));
    QVERIFY(QFile::exists(path));

    paper::PdfPreview preview;
    preview.resize(500, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    QCOMPARE(preview.pageCount(), 3);

    const QList<paper::PdfPageWidget*> pages =
        preview.findChildren<paper::PdfPageWidget*>();
    QCOMPARE(pages.size(), 3);
    QVERIFY(pages.at(0)->logicalSize().width() > 120);
    QVERIFY(pages.at(0)->logicalSize().height() > 200);

    QSignalSpy spy(&preview, &paper::PdfPreview::currentPageChanged);
    preview.gotoPage(2);
    QApplication::processEvents();
    QCOMPARE(preview.currentPage(), 2);
    QVERIFY(spy.count() >= 1);

    preview.nextPage();
    QCOMPARE(preview.currentPage(), 3);
    preview.prevPage();
    QCOMPARE(preview.currentPage(), 2);

    preview.zoomIn();
    QApplication::processEvents();
    QVERIFY(pages.at(0)->scale() > 0.5);
}

void TestPdfContinuousGui::rendersAtDevicePixelRatio() {
    QTemporaryDir dir;
    const QString path = makeThreePagePdf(dir.filePath(QStringLiteral("dpr.pdf")));
    QSharedPointer<QPdfDocument> doc(new QPdfDocument);
    QCOMPARE(doc->load(path), QPdfDocument::Error::None);
    paper::PdfPageWidget page(doc, 1, 1.0);
    page.show();
    QApplication::processEvents();
    const QSize logical = page.logicalSize();
    QVERIFY(logical.width() > 100 && logical.height() > 100);
    const QImage thumb = page.thumbnail(44);
    QVERIFY(!thumb.isNull());
    QVERIFY(thumb.width() == 44);
}

void TestPdfContinuousGui::reloadReturnsToFirstPage() {
    QTemporaryDir dir;
    const QString path = makeThreePagePdf(dir.filePath(QStringLiteral("reload.pdf")));
    paper::PdfPreview preview;
    preview.resize(500, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    auto verticalBar = [&preview]() -> QScrollBar* {
        for (QScrollBar* bar : preview.findChildren<QScrollBar*>()) {
            if (bar->orientation() == Qt::Vertical) return bar;
        }
        return nullptr;
    };
    QVERIFY(verticalBar() != nullptr);

    preview.gotoPage(3);
    QApplication::processEvents();
    QVERIFY(verticalBar()->value() > 0);

    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    QCOMPARE(preview.currentPage(), 1);
    QCOMPARE(verticalBar()->value(), 0);
}

void TestPdfContinuousGui::pageLabelMatchesVisiblePageAfterGoto() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeThreePagePdf(dir.filePath(QStringLiteral("label.pdf")));
    paper::PdfPreview preview;
    preview.resize(500, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    auto* label = preview.findChild<QLabel*>(QStringLiteral("pdfPageLabel"));
    QVERIFY(label != nullptr);
    QCOMPARE(label->text(), QStringLiteral("1 / 3"));

    // 跳页会移动滚动条；滚动回调不得把页码改回视口中心碰巧落在的上一页。
    preview.gotoPage(2);
    QApplication::processEvents();
    QCOMPARE(preview.currentPage(), 2);
    QCOMPARE(label->text(), QStringLiteral("2 / 3"));

    preview.gotoPage(3);
    QApplication::processEvents();
    QCOMPARE(preview.currentPage(), 3);
    QCOMPARE(label->text(), QStringLiteral("3 / 3"));
}

void TestPdfContinuousGui::firstPreviewPageShowsFirstPdfPage() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeTwoColorPdf(dir.filePath(QStringLiteral("colors.pdf")));

    paper::PdfPreview preview;
    preview.resize(520, 520);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    QCOMPARE(preview.pageCount(), 2);

    auto* first = preview.findChild<paper::PdfPageWidget*>(QStringLiteral("pdfPage_1"));
    auto* second = preview.findChild<paper::PdfPageWidget*>(QStringLiteral("pdfPage_2"));
    QVERIFY(first && second);

    const QColor c1 = samplePageColor(first);
    const QColor c2 = samplePageColor(second);
    QVERIFY2(c1.red() > c1.blue(), qPrintable(c1.name()));
    QVERIFY2(c2.blue() > c2.red(), qPrintable(c2.name()));
}

void TestPdfContinuousGui::pageWidgetUsesZeroBasedDocumentIndex() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makeTwoColorPdf(dir.filePath(QStringLiteral("index.pdf")));

    QSharedPointer<QPdfDocument> doc(new QPdfDocument);
    QCOMPARE(doc->load(path), QPdfDocument::Error::None);

    paper::PdfPageWidget first(doc, 1, 0.25);
    paper::PdfPageWidget second(doc, 2, 0.25);
    first.show();
    second.show();
    QApplication::processEvents();

    const QColor c1 = samplePageColor(&first);
    const QColor c2 = samplePageColor(&second);
    QVERIFY2(c1.red() > c1.blue(), qPrintable(c1.name()));
    QVERIFY2(c2.blue() > c2.red(), qPrintable(c2.name()));
}

QTEST_MAIN(TestPdfContinuousGui)
#include "test_pdf_continuous_gui.moc"
