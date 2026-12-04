#include <QtTest>

#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTabWidget>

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
    void importedTemplateAppearsInLibrary();
    void smartNewFromTemplateKeepsBodyStructure();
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

void TestTemplateGallery::importedTemplateAppearsInLibrary() {
    QTemporaryDir dir;
    TemplateLibrary library(dir.path());
    const QString tex = QStringLiteral(
        "%% name: 我的外部模板\n\\documentclass{ctexart}\n"
        "\\begin{document}\n\\section{自定义}\n正文\n\\end{document}\n");
    QFile file(dir.filePath(QStringLiteral("external.tex")));
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(tex.toUtf8());
    file.close();

    QString error;
    QVERIFY(library.addUserTemplate(QStringLiteral("我的外部模板"), tex, &error));
    QVERIFY(error.isEmpty());
    bool found = false;
    for (const TemplateRecord& record : library.templates()) {
        if (record.id.startsWith(QStringLiteral("user:"))) found = true;
    }
    QVERIFY(found);

    StyleManager styles(dir.filePath(QStringLiteral("styles.json")));
    TemplateStyleDialog dialog(&library, &styles, QStringLiteral("\\documentclass{article}"));
    dialog.show();
    auto* importButton = dialog.findChild<QPushButton*>(QStringLiteral("importTemplate"));
    QVERIFY(importButton != nullptr);
    QCOMPARE(importButton->text(), QStringLiteral("导入模板…"));
    auto* tabs = dialog.findChild<QTabWidget*>();
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->tabText(0), QStringLiteral("模板库"));
    QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("applyAndClose")) != nullptr);
    auto* category = dialog.findChild<QComboBox*>(QStringLiteral("templateCategory"));
    QVERIFY(category->findText(QStringLiteral("用户模板")) >= 0);
}

void TestTemplateGallery::smartNewFromTemplateKeepsBodyStructure() {
    QTemporaryDir dir;
    TemplateLibrary library(dir.path());
    const TemplateRecord thesis = library.find(QStringLiteral("builtin-thesis-cn"));
    QVERIFY(!thesis.id.isEmpty());

    const QString current = QStringLiteral(
        "\\documentclass{article}\n\\begin{document}\n"
        "\\section{绪论}\n本文研究语义同步机制。\\cite{key2025}\n"
        "\\section{研究方法}\n\\begin{table}[htbp]\n\\caption{实验数据}\n\\end{table}\n"
        "\\section{结果与分析}\n准确率显著提升。\n"
        "\\section{结论}\n总结如下。\n\\end{document}\n");

    QString summary;
    const QString result = TemplateLibrary::instantiateWithContent(
        current, thesis, &summary);
    QVERIFY2(result.contains(QStringLiteral("\\documentclass")), qPrintable(summary));
    QVERIFY(result.contains(QStringLiteral("本文研究语义同步机制")));
    QVERIFY(result.contains(QStringLiteral("\\cite{key2025}")));
    QVERIFY(result.contains(QStringLiteral("\\caption{实验数据}")));
    QVERIFY(result.contains(QStringLiteral("准确率显著提升")));
    QVERIFY(result.contains(QStringLiteral("总结如下")));
    QVERIFY(!result.contains(QStringLiteral("在这里概述研究背景")));
    QVERIFY2(summary.contains(QStringLiteral("识别")), qPrintable(summary));
    QVERIFY(summary.contains(QStringLiteral("匹配")));
}

QTEST_MAIN(TestTemplateGallery)
#include "test_template_gallery.moc"
