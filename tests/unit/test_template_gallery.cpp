#include <QtTest>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>

#include "StyleManager.h"
#include "TemplateLibrary.h"
#include "TemplateStyleDialog.h"

using namespace paper;
using namespace paper::convert;

class TestTemplateGallery : public QObject {
    Q_OBJECT

private slots:
    void catalogContainsAllEntries();
    void galleryFiltersAndApplies();
};

void TestTemplateGallery::catalogContainsAllEntries() {
    QTemporaryDir dir;
    TemplateLibrary library(dir.path());
    int catalog = 0;
    for (const TemplateRecord& record : library.templates()) {
        if (record.id.startsWith(QStringLiteral("catalog-"))) ++catalog;
        if (!record.id.startsWith(QStringLiteral("catalog-"))) continue;
        QVERIFY(!record.content.isEmpty());
        QVERIFY2(!record.sourceUrl.isEmpty(), qPrintable(record.id));
        QVERIFY2(record.content.contains(QStringLiteral("\\begin{document}")),
                 qPrintable(record.id));
        QVERIFY2(record.content.contains(QStringLiteral("\\end{document}")),
                 qPrintable(record.id));
    }
    QCOMPARE(catalog, 30);
    const TemplateRecord tju = library.find(QStringLiteral("catalog-tju"));
    QVERIFY(!tju.name.isEmpty());
    QVERIFY(tju.previewPath.startsWith(QStringLiteral(":/templates/")));
    QVERIFY(tju.content.contains(QStringLiteral("ctexrep")));
    QVERIFY(tju.content.contains(QStringLiteral("天津大学")));

    const TemplateRecord cv = library.find(QStringLiteral("catalog-awesome-cv"));
    QVERIFY(cv.content.contains(QStringLiteral("\\section{Profile}")));
    QVERIFY(TemplateLibrary::instantiate(cv).startsWith(QStringLiteral("% name:")));
}

void TestTemplateGallery::galleryFiltersAndApplies() {
    QTemporaryDir dir;
    TemplateLibrary library(dir.path());
    StyleManager styles(dir.filePath(QStringLiteral("styles.json")));
    TemplateStyleDialog dialog(&library, &styles,
        QStringLiteral("\\documentclass{article}\n\\begin{document}keep-body\\end{document}\n"));
    dialog.show();

    QListWidget* gallery = dialog.findChild<QListWidget*>(QStringLiteral("templateGallery"));
    QComboBox* category = dialog.findChild<QComboBox*>(QStringLiteral("templateCategory"));
    QLineEdit* search = dialog.findChild<QLineEdit*>(QStringLiteral("templateSearch"));
    QLabel* name = dialog.findChild<QLabel*>(QStringLiteral("templateDetailName"));
    QLabel* source = dialog.findChild<QLabel*>(QStringLiteral("templateSourceLink"));
    QLabel* image = dialog.findChild<QLabel*>(QStringLiteral("templatePreviewImage"));
    QTextBrowser* preview = dialog.findChild<QTextBrowser*>(QStringLiteral("templateSourcePreview"));
    QPushButton* apply = dialog.findChild<QPushButton*>(QStringLiteral("applyTemplate"));
    QVERIFY(gallery && category && search && name && source && image && preview && apply);
    QCOMPARE(gallery->count(), 33);

    int tjuRow = -1;
    for (int row = 0; row < gallery->count(); ++row) {
        if (gallery->item(row)->data(Qt::UserRole).toString() == QStringLiteral("catalog-tju")) {
            tjuRow = row;
            break;
        }
    }
    QVERIFY(tjuRow >= 0);
    gallery->setCurrentRow(tjuRow);
    QCOMPARE(name->text(), QStringLiteral("天津大学 · 学位论文"));
    QCOMPARE(source->property("sourceUrl").toString(),
             QStringLiteral("https://github.com/xnth97/TJUThesisLatexTemplate"));
    QVERIFY(image->pixmap().width() >= 400);
    QVERIFY(preview->toPlainText().contains(QStringLiteral("ctexrep")));
    apply->click();
    QVERIFY(dialog.changed());
    const QString result = dialog.resultSource();
    QVERIFY(result.contains(QStringLiteral("ctexrep")));
    QVERIFY(result.contains(QStringLiteral("keep-body")));

    int cvIndex = category->findText(QStringLiteral("简历 / CV"));
    QVERIFY(cvIndex >= 0);
    category->setCurrentIndex(cvIndex);
    QCOMPARE(gallery->count(), 11);

    category->setCurrentIndex(0);
    search->setText(QStringLiteral("天津"));
    QCOMPARE(gallery->count(), 1);
    search->clear();
    QCOMPARE(gallery->count(), 33);
}

QTEST_MAIN(TestTemplateGallery)
#include "test_template_gallery.moc"
