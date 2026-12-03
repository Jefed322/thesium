#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTextStream>

#include "DocxImportPipeline.h"
#include "DocxRevisionBridge.h"
#include "LossReport.h"
#include "PandocConverter.h"
#include "StyleManager.h"
#include "StructureWriter.h"
#include "TemplateLibrary.h"

using namespace paper;
using namespace paper::convert;

namespace {

PandocResult fakeRunnerWriteOutput(const QString&, const QStringList& args,
                                   int timeout) {
    Q_UNUSED(timeout);
    PandocResult result;
    for (int i = 0; i + 1 < args.size(); ++i) {
        if (args.at(i) != QStringLiteral("-o")) continue;
        QFile file(args.at(i + 1));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            result.error = file.errorString();
            return result;
        }
        if (args.contains(QStringLiteral("docx")) && args.contains(QStringLiteral("latex"))) {
            file.write("\\documentclass{article}\n\\begin{document}"
                       "\\unknownmacro{x}\\section{导入结果}"
                       "\\end{document}\n");
        } else {
            file.write("PK fake docx");
        }
        file.close();
        result.ok = true;
        result.outputPath = args.at(i + 1);
        result.exitCode = 0;
        return result;
    }
    result.error = QStringLiteral("no -o argument");
    return result;
}

} // namespace

class TestConversionUpgrade : public QObject {
    Q_OBJECT

private slots:
    void lossReportJson();
    void inspectDocxMarkers();
    void protectOpaqueMacrosRoundtrip();
    void importCreatesNewSource();
    void exportReportsLosses();
    void templateLibrary();
    void styleManager();
    void structureWriter();
    void docxRevisionBridge();
};

void TestConversionUpgrade::lossReportJson() {
    LossReport report;
    report.addWarning(QStringLiteral("W1"), QStringLiteral("表格降级"), QStringLiteral("详情"));
    report.addInfo(QStringLiteral("I1"), QStringLiteral("结构校验通过"));
    QCOMPARE(report.count(), 2);
    QVERIFY(report.hasWarnings());
    QVERIFY(!report.hasErrors());

    const LossReport loaded = LossReport::fromJson(report.toJson());
    QCOMPARE(loaded.count(), 2);
    QCOMPARE(loaded.items().first().code, QStringLiteral("W1"));
    QCOMPARE(loaded.items().first().message, QStringLiteral("表格降级"));
    QVERIFY(report.toHtml().contains(QStringLiteral("表格降级")));
}

void TestConversionUpgrade::inspectDocxMarkers() {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("marked.docx"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("PK\x03\x04 word/comments.xml w:ins w:del w:sdt w:fldChar");
    file.close();

    const LossReport report = DocxImportPipeline::inspectDocx(path);
    QVERIFY(!report.isEmpty());
    QVERIFY(report.toPlainText().contains(QStringLiteral("修订")));
    QVERIFY(report.toPlainText().contains(QStringLiteral("批注")));
}

void TestConversionUpgrade::protectOpaqueMacrosRoundtrip() {
    const QString source = QStringLiteral("\\unknownmacro{x} \\section{已知命令}");
    const ProtectedSource protectedSource =
        DocxImportPipeline::protectOpaqueMacros(source);
    QVERIFY(!protectedSource.text.contains(QStringLiteral("\\unknownmacro")));
    QVERIFY(protectedSource.text.contains(QStringLiteral("\\section")));
    QCOMPARE(DocxImportPipeline::restoreOpaqueMacros(protectedSource.text,
                                                     protectedSource), source);
}

void TestConversionUpgrade::importCreatesNewSource() {
    QTemporaryDir dir;
    const QString docx = dir.filePath(QStringLiteral("in.docx"));
    QFile file(docx);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("PK word/comments.xml");
    file.close();

    DocxConvertOptions options;
    options.workDir = dir.filePath(QStringLiteral("imported"));
    options.pandocPath = QStringLiteral("fake-pandoc");
    DocxImportPipeline pipeline(options);
    pipeline.setRunner(fakeRunnerWriteOutput);

    const DocxImportPipeline::ImportResult result = pipeline.importFile(docx);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(QFile::exists(result.texPath));
    QVERIFY(result.source.contains(QStringLiteral("\\unknownmacro{x}")));
    QVERIFY(result.structureNodeCount > 0);
    QVERIFY(result.report.toPlainText().contains(QStringLiteral("结构校验通过")));
    QVERIFY(result.report.toPlainText().contains(QStringLiteral("批注")));
}

void TestConversionUpgrade::exportReportsLosses() {
    QTemporaryDir dir;
    const QString tex = dir.filePath(QStringLiteral("paper.tex"));
    QFile source(tex);
    QVERIFY(source.open(QIODevice::WriteOnly | QIODevice::Text));
    QTextStream(&source) << "\\newcommand{\\foo}{x}\n"
                            "\\begin{document}\\multirow{2}{*}{A}\\end{document}\n";
    source.close();

    DocxConvertOptions options;
    options.pandocPath = QStringLiteral("fake-pandoc");
    options.referenceDoc = dir.filePath(QStringLiteral("reference.docx"));
    DocxImportPipeline pipeline(options);
    pipeline.setRunner(fakeRunnerWriteOutput);

    const QString out = dir.filePath(QStringLiteral("paper.docx"));
    const DocxImportPipeline::ExportResult result = pipeline.exportFile(tex, out);
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY(result.report.toPlainText().contains(QStringLiteral("自定义宏")));
    QVERIFY(result.report.toPlainText().contains(QStringLiteral("multirow")));
}

void TestConversionUpgrade::templateLibrary() {
    QTemporaryDir dir;
    TemplateLibrary library(dir.path());
    QVERIFY(library.templates().size() >= 3);

    const TemplateRecord thesis = library.find(QStringLiteral("builtin-thesis-cn"));
    QVERIFY(!thesis.content.isEmpty());

    const QString current = QStringLiteral("\\documentclass{article}\n"
                                           "\\begin{document} keep-body \\end{document}\n");
    const QString applied = TemplateLibrary::apply(current, thesis);
    QVERIFY(applied.contains(QStringLiteral("keep-body")));
    QVERIFY(applied.contains(QStringLiteral("ctexart")));

    QString error;
    QVERIFY(library.addUserTemplate(QStringLiteral("自定义模板"),
                                    QStringLiteral("\\documentclass{article}"), &error));
    const QVector<TemplateRecord> all = library.templates();
    QString userId;
    for (const TemplateRecord& record : all) {
        if (record.id.startsWith(QStringLiteral("user:"))) userId = record.id;
    }
    QVERIFY(!userId.isEmpty());
    QVERIFY(library.removeUserTemplate(userId, &error));
}

void TestConversionUpgrade::styleManager() {
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("styles.json"));
    StyleManager manager(file);
    QVERIFY(manager.profiles().size() >= 3);

    StyleProfile custom = manager.find(QStringLiteral("builtin-ieee"));
    custom.id.clear();
    custom.builtin = false;
    custom.name = QStringLiteral("我的样式");
    QString error;
    QVERIFY(manager.saveProfile(custom, &error));
    StyleManager reloaded(file);
    bool found = false;
    for (const StyleProfile& profile : reloaded.profiles()) {
        if (profile.name == QStringLiteral("我的样式")) found = true;
    }
    QVERIFY(found);

    const QString source = QStringLiteral("\\documentclass{article}\n"
                                          "\\begin{document}body\\end{document}\n");
    const QString once = StyleManager::applyToSource(source, custom);
    const QString twice = StyleManager::applyToSource(once, custom);
    QCOMPARE(twice.count(QStringLiteral("PAPERSTUDIO_STYLE_BEGIN")), 1);
    QVERIFY(twice.contains(QStringLiteral("body")));
    QVERIFY(StyleManager::preamble(custom).contains(QStringLiteral("geometry")));
}

void TestConversionUpgrade::structureWriter() {
    StructureTree tree;
    tree.source = QStringLiteral("Hello");
    tree.root = StructureNodePtr::create();
    auto child = StructureNodePtr::create();
    child->role = StructureRole::Paragraph;
    child->textStart = 0;
    child->textEnd = 5;
    child->editableText = QStringLiteral("Hi");
    tree.root->children.append(child);
    tree.rebuildIndex();

    StructureWriter::Options options;
    options.wrapBareBody = false;
    QString error;
    QCOMPARE(StructureWriter::fromTree(tree, options, &error), QStringLiteral("Hi"));
    QVERIFY(error.isEmpty());
    child->editableText = tree.source; // 恢复为原文后再验证无编辑往返
    options.wrapBareBody = false;
    QCOMPARE(StructureWriter::fromTree(tree, options), tree.source); // 无编辑时不改原文
}

void TestConversionUpgrade::docxRevisionBridge() {
    const QString xml = QStringLiteral(
        "<w:r><w:ins w:id=\"1\" w:author=\"Alice\" w:date=\"2026-01-01T00:00:00Z\">"
        "<w:r><w:t>new</w:t></w:r></w:ins>"
        "<w:del w:id=\"2\" w:author=\"Bob\" w:date=\"2026-01-02T00:00:00Z\">"
        "<w:r><w:delText>old</w:delText></w:r></w:del></w:r>");
    const QVector<DocxRevisionRecord> records = DocxRevisionBridge::parseWml(xml);
    QCOMPARE(records.size(), 2);
    QCOMPARE(records.first().type, QStringLiteral("insert"));
    QCOMPARE(records.first().text, QStringLiteral("new"));
    QCOMPARE(records.last().type, QStringLiteral("delete"));

    const QVector<Revision> revisions = DocxRevisionBridge::toRevisions(records);
    QCOMPARE(revisions.size(), 2);
    QCOMPARE(revisions.first().inserted, QStringLiteral("new"));
    QVERIFY(DocxRevisionBridge::toWml(revisions).contains(QStringLiteral("w:ins")));
    QVERIFY(DocxRevisionBridge::toWml(revisions).contains(QStringLiteral("w:del")));
}

QTEST_MAIN(TestConversionUpgrade)
#include "test_conversion_upgrade.moc"
