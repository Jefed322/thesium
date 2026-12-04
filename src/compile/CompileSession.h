#pragma once

#include <QString>
#include <QStringList>

namespace paper {

/**
 * 一次编译所需的工程准备结果。
 * lineOffset：包装 preamble 占用的行数；编译日志行号减去它才是用户源码行号。
 */
struct CompileSessionResult {
    bool ok = false;
    QString texPath;
    QString bibPath;
    QString outDir;
    int lineOffset = 0;
    QString error;
    QStringList normalizedSymbols;   // 编译期自动转换的 Unicode 符号（U+XXXX）
    QStringList bibliographyFixes;   // 自动修复的参考文献配置说明
};

/**
 * 把「当前源码 + 本地文献库」准备为可编译工程：
 *  - 源码含 \documentclass → 原样落盘；
 *  - 否则套 ctexart 最小 preamble（片段模式），支撑中文与公式；
 *  - 始终导出 references.bib；若源码未声明 bibliography，则自动补一行；
 *  - sourceDir 非空时，把 \includegraphics / \input / \include / \addbibresource
 *    引用的本地相对资源镜像到工作目录，保证在构建目录内也能找到 figures/ 等素材。
 *
 * 只写工作目录内的 main.tex / references.bib 及镜像副本，不触碰用户原始文件。
 */
/**
 * styledBbl 非空时使用 CSL 引擎预渲染的 thebibliography 片段，
 * 不再写 \bibliographystyle/\bibliography，避免 plainnat 硬编码。
 * citationStyleId 仅用于选择 natbib 的 numbers / authoryear 选项。
 */
CompileSessionResult prepareCompile(const QString& source,
                                    const QString& bibText,
                                    const QString& workDir,
                                    const QString& styledBbl = QString(),
                                    const QString& citationStyleId = QString(),
                                    const QString& sourceDir = QString());

} // namespace paper
