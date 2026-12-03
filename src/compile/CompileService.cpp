#include "CompileService.h"
#include <QProcess>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QRegularExpression>

namespace paper {

CompileService::CompileService(QObject* parent) : QObject(parent) {}

void CompileService::setTectonicPath(const QString& path) { m_tectonicPath = path; }

CompileResult CompileService::compile(const QString& texPath, const QString& outdir,
                                      bool synctex, int timeoutMs) {
    CompileResult result;
    if (m_tectonicPath.isEmpty()) {
        result.log = QStringLiteral("未设置 Tectonic 可执行文件路径");
        return result;
    }
    QDir().mkpath(outdir);

    QStringList args;
    args << QStringLiteral("-X") << QStringLiteral("compile");
    if (synctex) args << QStringLiteral("--synctex"); // 0.17+ 为布尔开关
    args << QStringLiteral("--outdir") << outdir << texPath;

    QProcess proc;
    QElapsedTimer timer;
    timer.start();
    proc.start(m_tectonicPath, args);
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished();
        result.log = QStringLiteral("编译超时");
        result.durationMs = timer.elapsed();
        return result;
    }
    const QByteArray out = proc.readAllStandardOutput();
    const QByteArray err = proc.readAllStandardError();
    const QString log = QString::fromUtf8(out) + QStringLiteral("\n") + QString::fromUtf8(err);
    result.log = log.left(20000);
    result.durationMs = timer.elapsed();
    result.errors = parseLog(log);

    const QFileInfo fi(texPath);
    const QString stem = fi.completeBaseName();
    const QString pdf = QDir(outdir).filePath(stem + QStringLiteral(".pdf"));
    const QString syn = QDir(outdir).filePath(stem + QStringLiteral(".synctex.gz"));
    result.ok = proc.exitCode() == 0 && QFileInfo::exists(pdf);
    if (QFileInfo::exists(pdf)) result.pdfPath = pdf;
    if (QFileInfo::exists(syn)) result.synctexPath = syn;
    return result;
}

QVector<CompileError> CompileService::parseLog(const QString& log) {
    QVector<CompileError> errors;
    static const QRegularExpression errLine(
        QStringLiteral("^(?:\\./)?(.+?\\.tex):(\\d+):\\s*(.+)$"));
    static const QRegularExpression warnLine(
        QStringLiteral("^(LaTeX Warning|Package .* Warning):\\s*(.+)$"));

    const auto lines = log.split(QLatin1Char('\n'));
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();
        auto m = errLine.match(line);
        if (m.hasMatch()) {
            CompileError e;
            e.file = m.captured(1);
            e.line = m.captured(2).toInt();
            e.message = m.captured(3).trimmed();
            e.kind = QStringLiteral("error");
            errors.append(e);
            continue;
        }
        if (warnLine.match(line).hasMatch()) {
            CompileError e;
            e.message = line;
            e.kind = QStringLiteral("warning");
            errors.append(e);
        }
    }
    return errors;
}

} // namespace paper
