// 预览页码自动检查：标签必须始终等于视口顶部实际所在的 PDF 页面。
// 可用 tools/check_preview_pages.ps1 一键运行。
#include <QtTest>
#include <QApplication>
#include <QSplitter>
#include <QFile>
#include <QLabel>
#include <QPainter>
#include <QPdfWriter>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QWidget>

#include "PdfPreview.h"
#include "PdfPageWidget.h"

class TestPreviewPageCheck : public QObject {
    Q_OBJECT

private slots:
    void firstPageVisibleAfterLoad();
    void labelFollowsManualScroll();
    void gotoDoesNotRaceWithDeferredReset();
    void hiddenLoadThenShowReturnsToFirstPage();
    void reparentKeepsLabelEqualToViewport();
    void reloadFromLaterPageResetsToFirst();
    void zoomKeepsLabelEqualToViewport();
    void userPdfLabelMatchesViewport();
};

static QString makePdf(const QString& path, int pages = 5) {
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(96);
    {
        QPainter p(&writer);
        for (int i = 0; i < pages; ++i) {
            // 只画几何图形，避免无字体环境 drawText 崩溃。
            p.fillRect(QRect(60, 80 + i * 6, 260 - i * 20, 10),
                       QColor::fromHsv(i * 50, 180, 200));
            if (i + 1 < pages) writer.newPage();
        }
    }
    return path;
}

static QScrollBar* bar(paper::PdfPreview& preview) {
    for (QScrollBar* b : preview.findChildren<QScrollBar*>()) {
        if (b->orientation() == Qt::Vertical) return b;
    }
    return nullptr;
}

static QLabel* label(paper::PdfPreview& preview) {
    return preview.findChild<QLabel*>(QStringLiteral("pdfPageLabel"));
}

static int labelPage(paper::PdfPreview& preview) {
    QLabel* l = label(preview);
    return l ? l->text().section(QLatin1Char('/'), 0, 0).trimmed().toInt() : -1;
}

static int scrollToPageTop(paper::PdfPreview& preview, int page) {
    QWidget* host = preview.findChild<QWidget*>(QStringLiteral("pdfPagesHost"));
    auto* target = preview.findChild<paper::PdfPageWidget*>(
        QStringLiteral("pdfPage_%1").arg(page));
    if (!host || !target) return -1;
    const int y = qMax(0, target->mapTo(host, QPoint(0, 0)).y() - 12);
    if (QScrollBar* b = bar(preview)) b->setValue(y);
    QApplication::processEvents();
    return y;
}

// 断言标签、内部页码、视口顶部三者一致。
#define CHECK_PAGE_IN_SYNC(preview)                                              \
    do {                                                                         \
        const int top = (preview).pageAtViewportTop();                           \
        QCOMPARE(labelPage(preview), top);                                       \
        QCOMPARE((preview).currentPage(), top);                                  \
    } while (false)

void TestPreviewPageCheck::firstPageVisibleAfterLoad() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = makePdf(dir.filePath(QStringLiteral("load.pdf")));
    QVERIFY(QFile::exists(path));

    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    QVERIFY(bar(preview) != nullptr);
    QCOMPARE(bar(preview)->value(), 0);
    QCOMPARE(labelPage(preview), 1);
    CHECK_PAGE_IN_SYNC(preview);

    // 第一页必须真的可见（而不是只把标签写成 1）。
    auto* first = preview.findChild<paper::PdfPageWidget*>(QStringLiteral("pdfPage_1"));
    QVERIFY(first != nullptr);
    QVERIFY(first->geometry().top() <= bar(preview)->value() + 20);
    QVERIFY(first->geometry().bottom() > bar(preview)->value());
}

void TestPreviewPageCheck::labelFollowsManualScroll() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("manual.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    for (int page : {2, 4, 3, 1}) {
        QVERIFY(scrollToPageTop(preview, page) >= 0);
        CHECK_PAGE_IN_SYNC(preview);
        QCOMPARE(labelPage(preview), page);
    }
}

void TestPreviewPageCheck::gotoDoesNotRaceWithDeferredReset() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("race.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();

    QVERIFY(preview.loadPdf(path));
    // 不 processEvents：模拟载入后立刻跳页，延迟复位不得把标签写回 1。
    preview.gotoPage(2);
    QApplication::processEvents();
    QCOMPARE(labelPage(preview), 2);
    CHECK_PAGE_IN_SYNC(preview);
}

void TestPreviewPageCheck::hiddenLoadThenShowReturnsToFirstPage() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("hidden.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    // 刻意不 show()：模拟在“可视化模式”编译，PDF 面板尚未显示。
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    QCOMPARE(labelPage(preview), 1);

    preview.show();
    QApplication::processEvents();
    QCOMPARE(bar(preview)->value(), 0);
    QCOMPARE(labelPage(preview), 1);
    CHECK_PAGE_IN_SYNC(preview);

    auto* first = preview.findChild<paper::PdfPageWidget*>(QStringLiteral("pdfPage_1"));
    QVERIFY(first != nullptr);
    QVERIFY(first->geometry().bottom() > bar(preview)->value());
}

void TestPreviewPageCheck::reparentKeepsLabelEqualToViewport() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("reparent.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    scrollToPageTop(preview, 3);
    QCOMPARE(labelPage(preview), 3);

    // 模拟 tri-pane：把预览重挂载到新的父控件并显示。
    QWidget host;
    QSplitter splitter(&host);
    splitter.resize(900, 520);
    preview.setParent(&splitter);
    splitter.addWidget(&preview);
    host.show();
    QApplication::processEvents();

    CHECK_PAGE_IN_SYNC(preview);
    QVERIFY(labelPage(preview) >= 1);
    QVERIFY(labelPage(preview) <= preview.pageCount());

    // 栈上 preview 必须离开 splitter，否则 splitter 析构会先删掉它，造成二次析构。
    preview.setParent(nullptr);
}

void TestPreviewPageCheck::reloadFromLaterPageResetsToFirst() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("reload.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    QVERIFY(scrollToPageTop(preview, 4) >= 0);
    QCOMPARE(labelPage(preview), 4);

    QVERIFY(preview.loadPdf(path));  // 重新编译同一份文档
    QApplication::processEvents();
    QCOMPARE(bar(preview)->value(), 0);
    QCOMPARE(labelPage(preview), 1);
    CHECK_PAGE_IN_SYNC(preview);
}

void TestPreviewPageCheck::zoomKeepsLabelEqualToViewport() {
    QTemporaryDir dir;
    const QString path = makePdf(dir.filePath(QStringLiteral("zoom.pdf")));
    paper::PdfPreview preview;
    preview.resize(520, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();

    QVERIFY(scrollToPageTop(preview, 3) >= 0);
    QCOMPARE(labelPage(preview), 3);
    preview.zoomIn();
    QApplication::processEvents();
    CHECK_PAGE_IN_SYNC(preview);
}

void TestPreviewPageCheck::userPdfLabelMatchesViewport() {
    const QString path = qEnvironmentVariable("THESIUM_PREVIEW_CHECK_PDF");
    if (path.isEmpty()) QSKIP("未通过 THESIUM_PREVIEW_CHECK_PDF 提供外部 PDF");
    QVERIFY2(QFile::exists(path), qPrintable(path));

    paper::PdfPreview preview;
    preview.resize(560, 420);
    preview.show();
    QVERIFY(preview.loadPdf(path));
    QApplication::processEvents();
    CHECK_PAGE_IN_SYNC(preview);
    QCOMPARE(labelPage(preview), 1);

    if (preview.pageCount() >= 2) {
        scrollToPageTop(preview, 2);
        CHECK_PAGE_IN_SYNC(preview);
        QCOMPARE(labelPage(preview), 2);
    }
}

QTEST_MAIN(TestPreviewPageCheck)
#include "test_preview_page_check.moc"
