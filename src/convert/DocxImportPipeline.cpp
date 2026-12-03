#include "DocxImportPipeline.h"

#include "IncrementalParser.h"
#include "StructureConverter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

namespace paper {
namespace convert {

namespace {

struct DocxMarker {
    QByteArray needle;
    QString code;
    QString message;
    LossSeverity severity;
};

const QVector<DocxMarker>& docxMarkers() {
    static const QVector<DocxMarker> markers = {
        { QByteArrayLiteral("word/comments.xml"), QStringLiteral("DOCX_COMMENTS"),
          QStringLiteral("Word 批注不会被 Pandoc 完整映射"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:ins"), QStringLiteral("DOCX_TRACK_INSERT"),
          QStringLiteral("检测到修订插入标记，将以普通文本导入"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:del"), QStringLiteral("DOCX_TRACK_DELETE"),
          QStringLiteral("检测到修订删除标记，将按 Pandoc 规则处理"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:sdt"), QStringLiteral("DOCX_CONTENT_CONTROL"),
          QStringLiteral("内容控件/窗体域将退化为普通文本"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:fldChar"), QStringLiteral("DOCX_FIELD"),
          QStringLiteral("Word 域代码无法完整保留"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:object"), QStringLiteral("DOCX_OLE"),
          QStringLiteral("嵌入 OLE 对象无法导入"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:pict"), QStringLiteral("DOCX_LEGACY_DRAWING"),
          QStringLiteral("旧式浮动图形可能丢失"),
          LossSeverity::Warning },
        { QByteArrayLiteral("charts/chart"), QStringLiteral("DOCX_CHART"),
          QStringLiteral("图表对象无法转换为 LaTeX 图表"),
          LossSeverity::Warning },
        { QByteArrayLiteral("diagrams/"), QStringLiteral("DOCX_SMARTART"),
          QStringLiteral("SmartArt 无法转换为结构化 LaTeX"),
          LossSeverity::Warning },
        { QByteArrayLiteral("w:hyperlink"), QStringLiteral("DOCX_HYPERLINK"),
          QStringLiteral("超链接将按 Pandoc 规则转换"),
          LossSeverity::Info },
    };
    return markers;
}

const QSet<QString>& knownMacros() {
    static const QSet<QString> known = {
        QStringLiteral("documentclass"), QStringLiteral("usepackage"),
        QStringLiteral("begin"), QStringLiteral("end"),
        QStringLiteral("section"), QStringLiteral("subsection"),
        QStringLiteral("subsubsection"), QStringLiteral("paragraph"),
        QStringLiteral("textbf"), QStringLiteral("textit"),
        QStringLiteral("emph"), QStringLiteral("underline"),
        QStringLiteral("cite"), QStringLiteral("citep"),
        QStringLiteral("citet"), QStringLiteral("ref"),
        QStringLiteral("eqref"), QStringLiteral("label"),
        QStringLiteral("includegraphics"), QStringLiteral("caption"),
        QStringLiteral("centering"), QStringLiteral("item"),
        QStringLiteral("newpage"), QStringLiteral("clearpage"),
        QStringLiteral("bibliography"), QStringLiteral("bibliographystyle"),
        QStringLiteral("tableofcontents"), QStringLiteral("mathbf"),
        QStringLiteral("mathrm"), QStringLiteral("mathit"),
        QStringLiteral("mathbb"), QStringLiteral("text"),
        QStringLiteral("sqrt"), QStringLiteral("frac"),
        QStringLiteral("left"), QStringLiteral("right"),
        QStringLiteral("sum"), QStringLiteral("int"),
        QStringLiteral("alpha"), QStringLiteral("beta"),
        QStringLiteral("gamma"), QStringLiteral("pi"),
        QStringLiteral("quad"), QStringLiteral("qquad"),
    };
    return known;
}

int countNodes(const StructureNode* node) {
    if (!node) return 0;
    int count = 1;
    for (const StructureNodePtr& child : node->children) {
        count += countNodes(child.data());
    }
    return count;
}

QString sanitizeFileName(const QString& name) {
    QString out = name.trimmed();
    out.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")),
                QStringLiteral("_"));
    return out.isEmpty() ? QStringLiteral("imported") : out;
}

} // namespace

DocxImportPipeline::DocxImportPipeline(DocxConvertOptions options)
    : m_options(std::move(options)) {
    if (m_options.pandocPath.isEmpty()) {
        m_options.pandocPath = QStringLiteral("pandoc");
    }
}

void DocxImportPipeline::setRunner(Runner runner) {
    m_runner = std::move(runner);
}

QString DocxImportPipeline::defaultWorkDir(const QString& inputPath) {
    const QFileInfo info(inputPath);
    return info.absoluteDir().absoluteFilePath(QStringLiteral(".paperstudio-import"));
}

QStringList DocxImportPipeline::buildImportArgs(const QString& docxPath,
                                                const QString& texPath,
                                                const DocxConvertOptions& options) {
    return PandocConverter::buildArgsDocxToTex(docxPath, texPath, options.mediaDir);
}

QStringList DocxImportPipeline::buildExportArgs(const QString& texPath,
                                                const QString& docxPath,
                                                const DocxConvertOptions& options) {
    QStringList args = PandocConverter::buildArgsTexToDocx(texPath, docxPath,
                                                           options.workDir);
    if (!options.referenceDoc.isEmpty()) {
        const int outputIndex = args.indexOf(QStringLiteral("-o"));
        if (outputIndex >= 0) {
            args.insert(outputIndex, options.referenceDoc);
            args.insert(outputIndex, QStringLiteral("--reference-doc"));
        }
    }
    return args;
}

LossReport DocxImportPipeline::inspectDocx(const QString& docxPath) {
    LossReport report;
    QFile file(docxPath);
    if (!file.open(QIODevice::ReadOnly)) {
        report.addError(QStringLiteral("DOCX_READ_FAILED"),
                        QStringLiteral("无法读取 Word 文档"), file.errorString());
        return report;
    }
    const QByteArray data = file.readAll();
    file.close();
    for (const DocxMarker& marker : docxMarkers()) {
        if (data.contains(marker.needle)) {
            report.add(marker.code, marker.message, QString(), marker.severity);
        }
    }
    return report;
}

ProtectedSource DocxImportPipeline::protectOpaqueMacros(const QString& source) {
    ProtectedSource result;
    result.text = source;

    QString prefix = QStringLiteral("PAPERSTUDIOOPAQUE_");
    while (result.text.contains(prefix)) prefix += QStringLiteral("X");

    const QRegularExpression macroPattern(
        QStringLiteral("\\\\([A-Za-z@]+\\*?)"));
    QSet<QString> protectedCommands;
    int index = 0;
    QRegularExpressionMatchIterator it = macroPattern.globalMatch(source);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const QString command = match.captured(1);
        if (knownMacros().contains(command) || protectedCommands.contains(command)) {
            continue;
        }
        protectedCommands.insert(command);

        const QString placeholder = prefix + QString::number(index++)
            + QStringLiteral("_END");
        const QString fullMatch = match.captured(0);
        result.replacements.insert(placeholder, fullMatch);
        result.text.replace(match.capturedStart(0), match.capturedLength(0), placeholder);
        // 替换改变了后续匹配位置，重新从头扫描剩余未知命令。
        it = macroPattern.globalMatch(result.text);
    }
    return result;
}

QString DocxImportPipeline::restoreOpaqueMacros(
    const QString& source, const ProtectedSource& protectedSource) {
    QString result = source;
    for (auto it = protectedSource.replacements.constBegin();
         it != protectedSource.replacements.constEnd(); ++it) {
        result.replace(it.key(), it.value());
    }
    return result;
}

DocxImportPipeline::ImportResult DocxImportPipeline::importFile(
    const QString& docxPath) const {
    ImportResult result;
    result.report = inspectDocx(docxPath);
    if (result.report.hasErrors()) {
        result.error = result.report.items().first().message;
        return result;
    }

    const QString workDir = m_options.workDir.isEmpty()
        ? defaultWorkDir(docxPath) : m_options.workDir;
    QDir().mkpath(workDir);
    const QString base = sanitizeFileName(QFileInfo(docxPath).completeBaseName());
    const QString texPath = QDir(workDir).absoluteFilePath(base + QStringLiteral(".tex"));
    QFile::remove(texPath);

    const QStringList args = buildImportArgs(docxPath, texPath, m_options);
    PandocResult converted;
    if (m_runner) {
        converted = m_runner(m_options.pandocPath, args, m_options.timeoutMs);
    } else {
        converted = PandocConverter::run(m_options.pandocPath, args,
                                         m_options.timeoutMs);
    }
    if (!converted.ok) {
        result.error = converted.error.isEmpty()
            ? QStringLiteral("Word 转换失败") : converted.error;
        result.report.addError(QStringLiteral("PANDOC_IMPORT_FAILED"),
                               QStringLiteral("Word → LaTeX 转换失败"),
                               result.error);
        return result;
    }

    QFile generated(texPath);
    if (!generated.open(QIODevice::ReadOnly | QIODevice::Text)) {
        result.error = generated.errorString();
        result.report.addError(QStringLiteral("IMPORTED_READ_FAILED"),
                               QStringLiteral("无法读取转换产物"),
                               result.error);
        return result;
    }
    const QString rawSource = QString::fromUtf8(generated.readAll());
    generated.close();

    const ProtectedSource protectedSource = protectOpaqueMacros(rawSource);
    const IncrementalParser parser;
    const AstNode::Ptr ast = parser.parseFull(protectedSource.text);
    const StructureTree tree = StructureConverter::fromAst(ast, protectedSource.text);
    result.structureNodeCount = countNodes(tree.root.data());

    if (tree.toSource(protectedSource.text) != protectedSource.text) {
        result.report.addError(QStringLiteral("STRUCTURE_ROUNDTRIP_FAILED"),
                               QStringLiteral("结构树无法逐字还原转换产物"));
        result.error = QStringLiteral("结构校验失败：转换产物无法无损往返");
        return result;
    }
    result.report.addInfo(QStringLiteral("STRUCTURE_OK"),
                          QStringLiteral("结构校验通过"),
                          QStringLiteral("共 %1 个结构节点，未修改不透明宏")
                              .arg(result.structureNodeCount));

    const QString finalSource = restoreOpaqueMacros(protectedSource.text,
                                                    protectedSource);
    QSaveFile out(texPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        result.error = out.errorString();
        return result;
    }
    out.write(finalSource.toUtf8());
    if (!out.commit()) {
        result.error = out.errorString();
        return result;
    }

    result.ok = true;
    result.texPath = texPath;
    result.source = finalSource;
    return result;
}

DocxImportPipeline::ExportResult DocxImportPipeline::exportFile(
    const QString& texPath, const QString& docxPath) const {
    ExportResult result;
    QFile sourceFile(texPath);
    if (!sourceFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        result.error = sourceFile.errorString();
        result.report.addError(QStringLiteral("SOURCE_READ_FAILED"),
                               QStringLiteral("无法读取 LaTeX 源码"),
                               result.error);
        return result;
    }
    const QString source = QString::fromUtf8(sourceFile.readAll());
    sourceFile.close();

    const QRegularExpression macroPattern(
        QStringLiteral("\\\\(?:newcommand|renewcommand|def|DeclareMathOperator)\\b"));
    if (macroPattern.match(source).hasMatch()) {
        result.report.addWarning(QStringLiteral("TEX_CUSTOM_MACRO"),
                                 QStringLiteral("自定义宏可能不在 Word 文档中有对应样式"));
    }
    if (source.contains(QStringLiteral("\\multirow"))) {
        result.report.addWarning(QStringLiteral("TEX_MULTIROW"),
                                 QStringLiteral("multirow 表格导出到 Word 时可能拆分为普通单元格"));
    }
    if (source.contains(QStringLiteral("\\includegraphics"))) {
        result.report.addInfo(QStringLiteral("TEX_IMAGE"),
                              QStringLiteral("图片将嵌入导出文档"));
    }

    const QStringList args = buildExportArgs(texPath, docxPath, m_options);
    PandocResult converted;
    if (m_runner) {
        converted = m_runner(m_options.pandocPath, args, m_options.timeoutMs);
    } else {
        converted = PandocConverter::run(m_options.pandocPath, args,
                                         m_options.timeoutMs);
    }
    if (!converted.ok) {
        result.error = converted.error.isEmpty()
            ? QStringLiteral("Word 导出失败") : converted.error;
        result.report.addError(QStringLiteral("PANDOC_EXPORT_FAILED"),
                               QStringLiteral("LaTeX → Word 转换失败"),
                               result.error);
        return result;
    }

    result.ok = true;
    result.docxPath = docxPath;
    result.report.addInfo(QStringLiteral("EXPORT_OK"),
                          QStringLiteral("导出完成"),
                          QStringLiteral("Word 视图以 Microsoft Word 复核为准"));
    return result;
}

} // namespace convert
} // namespace paper
