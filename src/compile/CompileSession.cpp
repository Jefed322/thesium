#include "CompileSession.h"

#include "UnicodeMathNormalizer.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace paper {

namespace {

/** 片段模式下允许源码自带 document 环境，提取其正文避免嵌套。 */
QString unwrapBody(const QString& source) {
    if (source.contains(QStringLiteral("\\documentclass"))) return source;
    static const QRegularExpression re(
        QStringLiteral("\\\\begin\\s*\\{\\s*document\\s*\\}([\\s\\S]*)\\\\end\\s*\\{\\s*document\\s*\\}"));
    const QRegularExpressionMatch m = re.match(source);
    return m.hasMatch() ? m.captured(1).trimmed() : source;
}

bool writeUtf8(const QString& path, const QString& text, QString* error) {
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error) *error = out.errorString();
        return false;
    }
    out.write(text.toUtf8());
    if (!out.commit()) {
        if (error) *error = out.errorString();
        return false;
    }
    return true;
}

bool copyFileTo(const QString& src, const QString& dst, QString* error) {
    QDir().mkpath(QFileInfo(dst).absolutePath());
    if (QFileInfo::exists(dst) && !QFile::remove(dst)) {
        if (error) *error = QStringLiteral("无法覆盖构建目录文件：") + dst;
        return false;
    }
    if (!QFile::copy(src, dst)) {
        if (error) *error = QStringLiteral("无法复制资源：") + src;
        return false;
    }
    return true;
}

bool copyDirTo(const QString& srcPath, const QString& dstPath, QString* error) {
    QDir src(srcPath);
    if (!QDir().mkpath(dstPath)) {
        if (error) *error = QStringLiteral("无法创建构建子目录：") + dstPath;
        return false;
    }
    const QFileInfoList entries =
        src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& entry : entries) {
        // 构建目录与版本目录不参与镜像，避免递归复制自身。
        if (entry.fileName() == QStringLiteral(".paperstudio-build") ||
            entry.fileName() == QStringLiteral(".paperstudio")) {
            continue;
        }
        const QString childDst = QDir(dstPath).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyDirTo(entry.absoluteFilePath(), childDst, error)) return false;
        } else if (!copyFileTo(entry.absoluteFilePath(), childDst, error)) {
            return false;
        }
    }
    return true;
}

/** 把源码里引用的本地相对资源复制进构建目录；绝对路径与含 .. 的路径跳过。 */
bool mirrorResource(const QString& sourceDir, const QString& workDir, QString rel,
                    const QStringList& probeSuffixes, QString* error) {
    rel = rel.trimmed();
    if (rel.size() >= 2 &&
        ((rel.startsWith(QLatin1Char('"')) && rel.endsWith(QLatin1Char('"'))) ||
         (rel.startsWith(QLatin1Char('\'')) && rel.endsWith(QLatin1Char('\''))))) {
        rel = rel.mid(1, rel.size() - 2).trimmed();
    }
    if (rel.isEmpty() || rel.contains(QLatin1Char('\\')) || rel.contains(QStringLiteral("://")) ||
        rel.startsWith(QLatin1Char('/')) || rel.contains(QStringLiteral(".."))) {
        return true;
    }

    QFileInfo candidate(QDir(sourceDir).filePath(rel));
    if (!candidate.exists()) {
        for (const QString& suffix : probeSuffixes) {
            QFileInfo probed(candidate.absoluteFilePath() + suffix);
            if (probed.exists()) {
                candidate = probed;
                rel += suffix;
                break;
            }
        }
    }
    if (!candidate.exists()) return true;
    if (candidate.absoluteFilePath().startsWith(QDir(workDir).absolutePath() + QLatin1Char('/'))) {
        return true;
    }

    const QString dst = QDir(workDir).filePath(QDir::fromNativeSeparators(rel));
    return candidate.isDir() ? copyDirTo(candidate.absoluteFilePath(), dst, error)
                             : copyFileTo(candidate.absoluteFilePath(), dst, error);
}

bool mirrorSourceResources(const QString& sourceDir, const QString& workDir,
                           const QString& source, QString* error) {
    if (sourceDir.isEmpty() || !QFileInfo(sourceDir).isDir()) return true;

    // 常见素材目录整体镜像，兼顾嵌套章节里未出现在主文件中的图表。
    static const QStringList commonDirs = {QStringLiteral("figures"), QStringLiteral("images"),
                                           QStringLiteral("figs"), QStringLiteral("pictures")};
    for (const QString& name : commonDirs) {
        QFileInfo dir(QDir(sourceDir).filePath(name));
        if (dir.isDir() && !copyDirTo(dir.absoluteFilePath(), QDir(workDir).filePath(name), error)) {
            return false;
        }
    }

    const QRegularExpression graphicsRe(
        QStringLiteral(R"(\\includegraphics(?:\[[^\]]*\])?\{([^}]+)\})"));
    const QRegularExpression includeRe(QStringLiteral(R"(\\(?:input|include)\{([^}]+)\})"));
    const QRegularExpression addBibRe(
        QStringLiteral(R"(\\addbibresource(?:\[[^\]]*\])?\{([^}]+)\})"));
    const QRegularExpression bibRe(QStringLiteral(R"(\\bibliography\{([^}]+)\})"));
    const QRegularExpression classRe(
        QStringLiteral(R"(\\documentclass(?:\[[^\]]*\])?\{([^}]+)\})"));

    QStringList imagePaths;
    QStringList texPaths;
    QStringList miscPaths;
    for (const QRegularExpressionMatch& m : graphicsRe.globalMatch(source)) imagePaths << m.captured(1);
    for (const QRegularExpressionMatch& m : includeRe.globalMatch(source)) texPaths << m.captured(1);
    for (const QRegularExpressionMatch& m : addBibRe.globalMatch(source)) miscPaths << m.captured(1);
    for (const QRegularExpressionMatch& m : bibRe.globalMatch(source)) {
        for (const QString& item : m.captured(1).split(QLatin1Char(','))) {
            const QString name = item.trimmed();
            if (!name.isEmpty() && name != QStringLiteral("references")) miscPaths << name;
        }
    }
    for (const QRegularExpressionMatch& m : classRe.globalMatch(source)) {
        const QString cls = m.captured(1).trimmed() + QStringLiteral(".cls");
        if (QFileInfo::exists(QDir(sourceDir).filePath(cls))) miscPaths << cls;
    }

    const QStringList imageSuffixes = {QStringLiteral(".pdf"), QStringLiteral(".png"),
                                       QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
                                       QStringLiteral(".eps")};
    const QStringList texSuffixes = {QStringLiteral(".tex")};
    QSet<QString> seen;
    for (const QString& raw : imagePaths + texPaths + miscPaths) {
        QString path = raw.trimmed();
        if (path.isEmpty() || seen.contains(path)) continue;
        seen.insert(path);
        const QStringList suffixes = imagePaths.contains(raw) ? imageSuffixes
                                    : texPaths.contains(raw) ? texSuffixes
                                                             : QStringList();
        if (!mirrorResource(sourceDir, workDir, path, suffixes, error)) return false;
    }
    return true;
}

/** 收集全文引用键，用于判断模板占位参考文献能否安全移除。 */
QStringList citedKeys(const QString& source) {
    static const QRegularExpression re(
        QStringLiteral("\\\\(?:cite|citep|citet|citeauthor|citeyear)\\s*\\{([^}]*)\\}"));
    QStringList keys;
    for (const QRegularExpressionMatch& m : re.globalMatch(source)) {
        for (const QString& key : m.captured(1).split(QLatin1Char(','))) {
            const QString trimmed = key.trimmed();
            if (!trimmed.isEmpty() && !keys.contains(trimmed)) keys.append(trimmed);
        }
    }
    return keys;
}

/**
 * 模板自带的 thebibliography 只有 ref1/ref2 占位项，和用户文献库里的 \cite{key}
 * 冲突时 PDF 会显示 [?]。若文献库确实给出了被引用条目，就移除占位块；
 * 用等长空行替换，保持源码行号与 SyncTeX 定位不变。
 */
QString removePlaceholderBibliography(const QString& source, const QString& bibText,
                                      QStringList* fixes) {
    if (bibText.trimmed().isEmpty()) return source;
    const QStringList keys = citedKeys(source);
    if (keys.isEmpty()) return source;

    static const QRegularExpression re(
        QStringLiteral("\\\\begin\\s*\\{\\s*thebibliography\\s*\\}[\\s\\S]*?"
                       "\\\\end\\s*\\{\\s*thebibliography\\s*\\}[ \\t]*\\n?"));
    const QRegularExpressionMatch m = re.match(source);
    if (!m.hasMatch()) return source;

    const QString block = m.captured();
    const bool placeholder = block.contains(QStringLiteral("\\bibitem{ref1"))
                          || block.contains(QStringLiteral("\\bibitem{ref2"));
    bool usable = false;
    for (const QString& key : keys) {
        if (bibText.contains(QStringLiteral("{") + key + QStringLiteral(","))
            || bibText.contains(QStringLiteral("{") + key + QStringLiteral("}"))) {
            usable = true;
            break;
        }
    }
    if (!placeholder || !usable) return source;

    const QString blank(block.count(QLatin1Char('\n')), QLatin1Char('\n'));
    QString result = source;
    result.replace(m.capturedStart(), block.size(), blank);
    if (fixes) fixes->append(QStringLiteral("已移除模板占位参考文献列表，改用文献库生成"));
    return result;
}

} // namespace

CompileSessionResult prepareCompile(const QString& source,
                                    const QString& bibText,
                                    const QString& workDir,
                                    const QString& styledBbl,
                                    const QString& citationStyleId,
                                    const QString& sourceDir) {
    CompileSessionResult result;
    result.outDir = workDir;

    QDir dir(workDir);
    if (!dir.mkpath(QStringLiteral("."))) {
        result.error = QStringLiteral("无法创建编译工作目录：") + workDir;
        return result;
    }

    const QString body = unwrapBody(source);
    const bool wrapped = !source.contains(QStringLiteral("\\documentclass"));
    QString fullText;
    int offset = 0;

    const bool authorDate = citationStyleId.contains(QStringLiteral("author-date"),
                                                     Qt::CaseInsensitive) ||
                            citationStyleId.contains(QStringLiteral("apa"), Qt::CaseInsensitive) ||
                            citationStyleId.contains(QStringLiteral("mla"), Qt::CaseInsensitive) ||
                            citationStyleId.contains(QStringLiteral("chicago"), Qt::CaseInsensitive);
    const QString natbibOption = authorDate
        ? QStringLiteral("authoryear") : QStringLiteral("numbers");
    const bool useStyledBbl = !styledBbl.trimmed().isEmpty();

    if (wrapped) {
        QString preamble = QStringLiteral("\\documentclass[UTF8,a4paper]{ctexart}\n"
                                          "\\usepackage{amsmath,amssymb}\n"
                                          "\\usepackage{geometry}\n"
                                          "\\usepackage{hyperref}\n")
            + QStringLiteral("\\usepackage[%1]{natbib}\n").arg(natbibOption);
        if (!useStyledBbl) preamble += QStringLiteral("\\bibliographystyle{plainnat}\n");
        preamble += QStringLiteral("\\begin{document}\n");
        offset = preamble.count(QChar('\n'));
        QString tail = QStringLiteral("\n\\end{document}\n");
        if (useStyledBbl) {
            tail.prepend(styledBbl.trimmed() + QStringLiteral("\n"));
        } else if (!body.contains(QStringLiteral("\\bibliography"))) {
            tail.prepend(QStringLiteral("\n\\bibliography{references}\n"));
        }
        fullText = preamble + body + tail;
    } else {
        fullText = body;
        if (useStyledBbl) {
            const int end = fullText.lastIndexOf(QStringLiteral("\\end{document}"));
            const QString block = QStringLiteral("\n") + styledBbl.trimmed() + QStringLiteral("\n");
            if (end >= 0) fullText.insert(end, block);
            else fullText += block;
        } else if (!fullText.contains(QStringLiteral("\\bibliography"))) {
            const int end = fullText.lastIndexOf(QStringLiteral("\\end{document}"));
            if (end >= 0) fullText.insert(end, QStringLiteral("\n\\bibliography{references}\n"));
            else fullText += QStringLiteral("\n\\bibliography{references}\n");
        }
    }

    fullText = removePlaceholderBibliography(fullText, bibText, &result.bibliographyFixes);
    const UnicodeMathNormalizer::Result normalized = UnicodeMathNormalizer::normalize(fullText);
    fullText = normalized.text;
    result.normalizedSymbols = normalized.symbols;

    result.texPath = dir.absoluteFilePath(QStringLiteral("main.tex"));
    result.bibPath = dir.absoluteFilePath(QStringLiteral("references.bib"));
    result.lineOffset = offset;

    if (!writeUtf8(result.texPath, fullText, &result.error)) {
        result.error.prepend(QStringLiteral("写入 main.tex 失败："));
        return result;
    }
    if (!writeUtf8(result.bibPath, bibText, &result.error)) {
        result.error.prepend(QStringLiteral("写入 references.bib 失败："));
        return result;
    }
    if (!mirrorSourceResources(sourceDir, workDir, source, &result.error)) {
        result.error.prepend(QStringLiteral("镜像编译资源失败："));
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace paper
