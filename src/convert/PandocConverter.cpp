#include "PandocConverter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace paper {

QStringList PandocConverter::buildArgsTexToDocx(const QString& input, const QString& output,
                                                const QString& resourceDir) {
    QStringList args;
    args << QStringLiteral("-f") << QStringLiteral("latex")
         << QStringLiteral("-t") << QStringLiteral("docx")
         << QStringLiteral("--standalone");
    if (!resourceDir.isEmpty()) {
        args << QStringLiteral("--resource-path") << resourceDir;
    }
    args << QStringLiteral("-o") << output << input;
    return args;
}

QStringList PandocConverter::buildArgsDocxToTex(const QString& input, const QString& output,
                                                const QString& mediaDir) {
    QStringList args;
    args << QStringLiteral("-f") << QStringLiteral("docx")
         << QStringLiteral("-t") << QStringLiteral("latex")
         << QStringLiteral("--wrap=none");
    if (!mediaDir.isEmpty()) {
        args << QStringLiteral("--extract-media") << mediaDir;
    }
    args << QStringLiteral("-o") << output << input;
    return args;
}

PandocResult PandocConverter::run(const QString& pandocPath, const QStringList& args,
                                  int timeoutMs) {
    PandocResult result;
    if (pandocPath.isEmpty()) {
        result.error = QStringLiteral("未配置 pandoc 路径");
        return result;
    }
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(pandocPath, args);
    if (!process.waitForStarted(10000)) {
        result.error = QStringLiteral("无法启动 pandoc：%1").arg(process.errorString());
        return result;
    }
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(1000);
        result.error = QStringLiteral("pandoc 转换超时（%1 ms）").arg(timeoutMs);
        return result;
    }
    result.exitCode = process.exitCode();
    const QString output = QString::fromUtf8(process.readAllStandardOutput());
    if (result.exitCode != 0) {
        result.error = output.trimmed().isEmpty()
            ? QStringLiteral("pandoc 返回退出码 %1").arg(result.exitCode)
            : output.trimmed().left(2000);
        return result;
    }
    for (int i = args.size() - 2; i >= 0; --i) {
        if (args.at(i) == QStringLiteral("-o") && i + 1 < args.size()) {
            const QString candidate = args.at(i + 1);
            if (QFile::exists(candidate)) {
                result.outputPath = candidate;
                result.ok = true;
                break;
            }
        }
    }
    if (!result.ok) result.error = QStringLiteral("pandoc 未生成输出文件");
    return result;
}

} // namespace paper
