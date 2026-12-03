#pragma once

#include "LossReport.h"
#include "PandocConverter.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>

namespace paper {
namespace convert {

struct DocxConvertOptions {
    QString pandocPath = QStringLiteral("pandoc");
    QString workDir;              // 为空时使用输入文件所在目录下的 .paperstudio-import
    QString mediaDir;             // --extract-media 目录，为空时 pandoc 默认行为
    QString referenceDoc;         // tex→docx 的 --reference-doc
    int timeoutMs = 120000;
};

struct ProtectedSource {
    QString text;
    QHash<QString, QString> replacements;  // placeholder -> 原文
};

/**
 * 结构化 Word 导入管线。
 *
 * 设计原则：
 * - Pandoc 只是独立进程工具，结果先落到新的 .tex 文件，绝不覆盖活动文档；
 * - 不透明宏在校验阶段用占位符保护，写出前逐字还原；
 * - 生成结果交给 IncrementalParser + StructureConverter 做结构校验；
 * - 所有降级项进入 LossReport，由 UI 明确告知用户。
 */
class DocxImportPipeline {
public:
    using Runner = std::function<PandocResult(const QString&, const QStringList&, int)>;

    explicit DocxImportPipeline(DocxConvertOptions options = {});

    /** 测试注入点：不传时使用 PandocConverter::run。 */
    void setRunner(Runner runner);

    static QString defaultWorkDir(const QString& inputPath);
    static QStringList buildImportArgs(const QString& docxPath, const QString& texPath,
                                       const DocxConvertOptions& options);
    static QStringList buildExportArgs(const QString& texPath, const QString& docxPath,
                                       const DocxConvertOptions& options);

    /** 从 .docx 二进制中探测 Word 特有结构，生成有损项。 */
    static LossReport inspectDocx(const QString& docxPath);

    /** 仅保护解析阶段不认识的宏命令；返回可用于结构校验的文本。 */
    static ProtectedSource protectOpaqueMacros(const QString& source);
    static QString restoreOpaqueMacros(const QString& source,
                                       const ProtectedSource& protectedSource);

    struct ImportResult {
        bool ok = false;
        QString texPath;
        QString source;
        QString error;
        LossReport report;
        int structureNodeCount = 0;
    };

    ImportResult importFile(const QString& docxPath) const;

    struct ExportResult {
        bool ok = false;
        QString docxPath;
        QString error;
        LossReport report;
    };

    ExportResult exportFile(const QString& texPath, const QString& docxPath) const;

private:
    DocxConvertOptions m_options;
    Runner m_runner;
};

} // namespace convert
} // namespace paper
