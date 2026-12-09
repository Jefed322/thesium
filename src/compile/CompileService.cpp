#include "CompileService.h"
#include "EngineProfile.h"
#include <QProcess>
#include <QProcessEnvironment>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QRegularExpression>

namespace paper {

CompileService::CompileService(QObject* parent) : QObject(parent) {}

void CompileService::setTectonicPath(const QString& path) {
    m_tectonicPath = path;
    m_engineId = QStringLiteral("tectonic");
    m_enginePath = path;
}

void CompileService::setEngineProfile(const QString& id, const QString& path) {
    m_engineId = id.isEmpty() ? QStringLiteral("tectonic") : id;
    m_enginePath = path;
    if (m_engineId == QStringLiteral("tectonic")) m_tectonicPath = path;
}

CompileResult CompileService::compile(const QString& texPath, const QString& outdir,
                                      bool synctex, int timeoutMs) {
    CompileResult result;
    const QString executable = m_engineId == QStringLiteral("tectonic")
                                   ? (m_enginePath.isEmpty() ? m_tectonicPath : m_enginePath)
                                   : m_enginePath;
    if (executable.isEmpty()) {
        result.log = m_engineId == QStringLiteral("tectonic")
                         ? QStringLiteral("未设置 Tectonic 可执行文件路径")
                         : QStringLiteral("未设置 XeLaTeX 可执行文件路径");
        return result;
    }
    QDir().mkpath(outdir);

    QStringList args;
    if (m_engineId == QStringLiteral("tectonic")) {
        // 全局参数必须位于 `-X compile` 之前。
        if (!m_options.bundleUrl.trimmed().isEmpty()) {
            args << QStringLiteral("--bundle") << m_options.bundleUrl.trimmed();
        }
        args << EngineProfileResolver::buildArgs(m_engineId, texPath, outdir, synctex);
        if (m_options.offline) args << QStringLiteral("--only-cached");
    } else {
        args = EngineProfileResolver::buildArgs(m_engineId, texPath, outdir, synctex);
    }

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (m_engineId == QStringLiteral("tectonic") && !m_options.cacheDir.trimmed().isEmpty()) {
        // Tectonic 0.15 用该环境变量覆盖宏包缓存目录；比命令行更稳（无版本差异）。
        QDir().mkpath(m_options.cacheDir.trimmed());
        env.insert(QStringLiteral("TECTONIC_CACHE_DIR"), m_options.cacheDir.trimmed());
    }
    proc.setProcessEnvironment(env);

    QElapsedTimer timer;
    timer.start();
    report({QStringLiteral("准备工程"), 3, QString()});
    proc.start(executable, args);
    if (!proc.waitForStarted(10000)) {
        result.log = QStringLiteral("无法启动编译引擎：") + executable;
        result.durationMs = timer.elapsed();
        return result;
    }

    QString log;
    CompileProgress progress{QStringLiteral("下载宏包"), 5, QString()};
    report(progress);

    // 轮询而不是一次性 waitForFinished：这样才能在中途回报阶段并响应取消。
    while (!proc.waitForFinished(200)) {
        const QByteArray chunk = proc.readAllStandardError();
        const QByteArray outChunk = proc.readAllStandardOutput();
        for (const QByteArray& raw : chunk.split('\n')) {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (line.isEmpty()) continue;
            log += line + QLatin1Char('\n');
            const CompileProgress next = classifyLine(line, progress);
            if (next.stage != progress.stage || next.percent != progress.percent) {
                progress = next;
                report(progress);
            }
        }
        for (const QByteArray& raw : outChunk.split('\n')) {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (!line.isEmpty()) log += line + QLatin1Char('\n');
        }
        if (shouldCancel()) {
            proc.kill();
            proc.waitForFinished(2000);
            result.cancelled = true;
            result.log = log + QStringLiteral("\n[已取消编译]");
            result.durationMs = timer.elapsed();
            return result;
        }
        if (timer.elapsed() > timeoutMs) {
            proc.kill();
            proc.waitForFinished(2000);
            result.timedOut = true;
            result.log = log + QStringLiteral("\n[编译超时]");
            result.durationMs = timer.elapsed();
            return result;
        }
    }
    log += QString::fromUtf8(proc.readAllStandardError());
    log += QString::fromUtf8(proc.readAllStandardOutput());

    result.log = log.left(200000);
    result.durationMs = timer.elapsed();
    result.errors = parseLog(log);

    const QFileInfo fi(texPath);
    const QString stem = fi.completeBaseName();
    const QString pdf = QDir(outdir).filePath(stem + QStringLiteral(".pdf"));
    const QString syn = QDir(outdir).filePath(stem + QStringLiteral(".synctex.gz"));
    result.ok = proc.exitCode() == 0 && QFileInfo::exists(pdf);
    if (QFileInfo::exists(pdf)) result.pdfPath = pdf;
    if (QFileInfo::exists(syn)) result.synctexPath = syn;
    if (result.ok) report({QStringLiteral("完成"), 100, QString()});
    return result;
}

CompileProgress CompileService::classifyLine(const QString& line, CompileProgress previous) {
    CompileProgress p = previous;
    p.detail = line;
    const QString lower = line.toLower();

    int percent = -1;
    static const QRegularExpression pct(QStringLiteral("(\\d{1,3})\\s*%"));
    const QRegularExpressionMatch m = pct.match(line);
    if (m.hasMatch()) percent = qBound(0, m.captured(1).toInt(), 99);

    if (lower.contains(QStringLiteral("downloading"))
        || lower.contains(QStringLiteral("fetching"))) {
        p.stage = QStringLiteral("下载宏包");
        p.percent = percent >= 0 ? qBound(5, percent / 2, 55) : 15;
    } else if (lower.contains(QStringLiteral("generating"))
               || lower.contains(QStringLiteral("format file"))
               || lower.contains(QStringLiteral("latex.fmt"))) {
        p.stage = QStringLiteral("生成格式");
        p.percent = 60;
    } else if (lower.contains(QStringLiteral("running tex"))
               || lower.contains(QStringLiteral("processing"))
               || lower.contains(QStringLiteral("note: rerunning"))) {
        p.stage = QStringLiteral("编译");
        p.percent = 80;
    } else if (lower.contains(QStringLiteral("writing"))
               || lower.contains(QStringLiteral("pdf"))) {
        p.stage = QStringLiteral("出 PDF");
        p.percent = 90;
    }
    return p;
}

bool CompileService::shouldCancel() const {
    return m_cancel && m_cancel->load();
}

void CompileService::report(const CompileProgress& progress) {
    if (m_progress) m_progress(progress);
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
            // Tectonic 会把字体缺字、Overfull 等 TeX 警告也写成 file:line: 形式，
            // 不能一律当作错误；否则用户会看到满屏红叉却不知道只是符号提示。
            const bool isWarning =
                e.message.contains(QStringLiteral("Missing character"), Qt::CaseInsensitive)
                || e.message.contains(QStringLiteral("Warning"), Qt::CaseInsensitive)
                || e.message.startsWith(QStringLiteral("Overfull"), Qt::CaseInsensitive)
                || e.message.startsWith(QStringLiteral("Underfull"), Qt::CaseInsensitive);
            e.kind = isWarning ? QStringLiteral("warning") : QStringLiteral("error");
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
