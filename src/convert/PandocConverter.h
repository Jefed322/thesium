#pragma once

#include <QString>
#include <QStringList>

namespace paper {

/** Pandoc 转换结果：导入/导出共用的轻量描述。 */
struct PandocResult {
    bool ok = false;
    QString outputPath;
    QString error;
    int exitCode = -1;
};

/**
 * Pandoc 外部进程转换器（v5.3）。
 *
 * 只做文件边界转换：.tex → .docx、.docx → .tex。
 * 导入产物落为新的 canonical .tex，绝不直接改写 live 文档视图。
 * 有损性由调用方在 UI 提示；复杂宏/表格/公式按 pandoc 规则处理。
 */
class PandocConverter {
public:
    /** 纯函数：构造 tex→docx 参数（便于单测）。 */
    static QStringList buildArgsTexToDocx(const QString& input, const QString& output,
                                          const QString& resourceDir = QString());

    /** 纯函数：构造 docx→tex 参数。 */
    static QStringList buildArgsDocxToTex(const QString& input, const QString& output,
                                          const QString& mediaDir = QString());

    /** 调用 pandoc 执行转换；pandocPath 为空时按调用方解析策略处理。 */
    static PandocResult run(const QString& pandocPath, const QStringList& args,
                            int timeoutMs = 120000);
};

} // namespace paper
