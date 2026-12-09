#include "CompileService.h"
#include "EngineProfile.h"
#include <QProcess>
#include <QProcessEnvironment>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QStandardPaths>

namespace paper {

namespace {

/** 在 xelatex 同目录、PATH 里找 biber / bibtex。 */
QString findEngineTool(const QString& enginePath, const QString& tool)
{
    QString name = tool;
#if defined(Q_OS_WIN)
    name += QStringLiteral(".exe");
#endif
    const QFileInfo engine(enginePath);
    if (engine.exists()) {
        const QString sibling = engine.absoluteDir().absoluteFilePath(name);
        if (QFileInfo::exists(sibling)) return sibling;
    }
    return QStandardPaths::findExecutable(name);
}

} // namespace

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
    const QString executable = m_engineId == QStringLiteral("tectonic")
                                   ? (m_enginePath.isEmpty() ? m_tectonicPath : m_enginePath)
                                   : m_enginePath;
    if (executable.isEmpty()) {
        CompileResult result;
        result.log = m_engineId == QStringLiteral("tectonic")
                         ? QStringLiteral("未设置 Tectonic 可执行文件路径")
                         : QStringLiteral("未设置 XeLaTeX 可执行文件路径");
        return result;
    }
    QDir().mkpath(outdir);
    if (m_engineId == QStringLiteral("tectonic")) {
        return compileTectonic(executable, texPath, outdir, synctex, timeoutMs);
    }
    return compileXelatex(executable, texPath, outdir, synctex, timeoutMs);
}

CompileResult CompileService::compileTectonic(const QString& executable, const QString& texPath,
                                              const QString& outdir, bool synctex,
                                              int timeoutMs) {
    CompileResult result;
    QStringList args;
    // 全局参数必须位于 `-X compile` 之前。
    if (!m_options.bundleUrl.trimmed().isEmpty()) {
        args << QStringLiteral("--bundle") << m_options.bundleUrl.trimmed();
    }
    args << EngineProfileResolver::buildArgs(m_engineId, texPath, outdir, synctex);
    if (m_options.offline) args << QStringLiteral("--only-cached");

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!m_options.cacheDir.trimmed().isEmpty()) {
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

CompileResult CompileService::compileXelatex(const QString& executable, const QString& texPath,
                                            const QString& outdir, bool synctex, int timeoutMs) {
    CompileResult result;
    QElapsedTimer timer;
    timer.start();
    report({QStringLiteral("准备工程"), 3, QString()});

    QString log;
    bool cancelled = false;
    bool timedOut = false;
    int exitCode = -1;

    // 第 1 趟：产出 .aux / .toc / .bcf，让参考文献工具和交叉引用有输入。
    if (!runXelatexPass(executable, texPath, outdir, synctex, timeoutMs, 1, &log,
                        &cancelled, &timedOut, &exitCode)) {
        result.log = QStringLiteral("无法启动编译引擎：") + executable;
        result.durationMs = timer.elapsed();
        return result;
    }
    if (cancelled || timedOut) {
        result.cancelled = cancelled;
        result.timedOut = timedOut;
        result.log = log + (cancelled ? QStringLiteral("\n[已取消编译]")
                                      : QStringLiteral("\n[编译超时]"));
        result.durationMs = timer.elapsed();
        return result;
    }

    const QFileInfo fi(texPath);
    const QString stem = fi.completeBaseName();

    // 参考文献：prepareCompile 会补 \bibliography{references}，所以几乎每篇都会走到这里。
    QFile texFile(texPath);
    QString source;
    if (texFile.open(QIODevice::ReadOnly)) {
        source = QString::fromUtf8(texFile.readAll());
        texFile.close();
    }
    const QString bibTool = EngineProfileResolver::bibliographyTool(source);
    if (!bibTool.isEmpty()) {
        report({QStringLiteral("处理参考文献"), 55, bibTool});
        runBibliographyTool(executable, bibTool, outdir, stem, timeoutMs, &log);
    }

    // 第 2、3 趟：TeX 明确要求重跑时才继续，最多三趟，避免病态文档死循环。
    for (int pass = 2; pass <= 3; ++pass) {
        if (!logNeedsAnotherPass(log)) break;
        report({QStringLiteral("编译（第 %1 趟）").arg(pass), 60 + pass * 8, QString()});
        if (!runXelatexPass(executable, texPath, outdir, synctex, timeoutMs, pass, &log,
                            &cancelled, &timedOut, &exitCode)) {
            break;
        }
        if (cancelled || timedOut) {
            result.cancelled = cancelled;
            result.timedOut = timedOut;
            result.log = log + (cancelled ? QStringLiteral("\n[已取消编译]")
                                          : QStringLiteral("\n[编译超时]"));
            result.durationMs = timer.elapsed();
            return result;
        }
    }

    result.log = log.left(200000);
    result.durationMs = timer.elapsed();
    result.errors = parseLog(log);

    const QString pdf = QDir(outdir).filePath(stem + QStringLiteral(".pdf"));
    const QString syn = QDir(outdir).filePath(stem + QStringLiteral(".synctex.gz"));
    result.ok = exitCode == 0 && QFileInfo::exists(pdf);
    if (QFileInfo::exists(pdf)) result.pdfPath = pdf;
    if (QFileInfo::exists(syn)) result.synctexPath = syn;
    if (result.ok) report({QStringLiteral("完成"), 100, QString()});
    return result;
}

bool CompileService::runXelatexPass(const QString& executable, const QString& texPath,
                                    const QString& outdir, bool synctex, int timeoutMs,
                                    int pass, QString* log, bool* cancelled, bool* timedOut,
                                    int* exitCode) {
    QProcess proc;
    proc.setWorkingDirectory(outdir);
    proc.setProgram(executable);
    proc.setArguments(EngineProfileResolver::buildArgs(m_engineId, texPath, outdir, synctex));

    QElapsedTimer passTimer;
    passTimer.start();
    const int basePercent = pass <= 1 ? 30 : 70;
    report({pass <= 1 ? QStringLiteral("编译")
                      : QStringLiteral("编译（第 %1 趟）").arg(pass),
            basePercent, QString()});
    proc.start();
    if (!proc.waitForStarted(10000)) return false;

    CompileProgress progress{QStringLiteral("编译"), basePercent, QString()};
    while (!proc.waitForFinished(200)) {
        const QByteArray chunk = proc.readAllStandardError();
        const QByteArray outChunk = proc.readAllStandardOutput();
        for (const QByteArray& raw : chunk.split('\n')) {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (line.isEmpty()) continue;
            *log += line + QLatin1Char('\n');
            const CompileProgress next = classifyLine(line, progress);
            if (next.stage != progress.stage || next.percent != progress.percent) {
                progress = next;
                report(progress);
            }
        }
        for (const QByteArray& raw : outChunk.split('\n')) {
            const QString line = QString::fromUtf8(raw).trimmed();
            if (!line.isEmpty()) *log += line + QLatin1Char('\n');
        }
        if (shouldCancel()) {
            proc.kill();
            proc.waitForFinished(2000);
            *cancelled = true;
            return true;
        }
        if (passTimer.elapsed() > timeoutMs) {
            proc.kill();
            proc.waitForFinished(2000);
            *timedOut = true;
            return true;
        }
    }
    *log += QString::fromUtf8(proc.readAllStandardError());
    *log += QString::fromUtf8(proc.readAllStandardOutput());
    *exitCode = proc.exitCode();
    return true;
}

void CompileService::runBibliographyTool(const QString& executable, const QString& tool,
                                         const QString& outdir, const QString& stem,
                                         int timeoutMs, QString* log) {
    const QString toolPath = findEngineTool(executable, tool);
    if (toolPath.isEmpty()) {
        *log += QStringLiteral("[未找到 %1，参考文献编号可能显示为 [?]]\n").arg(tool);
        return;
    }
    // biber 读 .bcf、bibtex 读 .aux；两者都在 outdir，用文件名（cwd 已切过去）最稳。
    QProcess proc;
    proc.setWorkingDirectory(outdir);
    proc.setProgram(toolPath);
    proc.setArguments({stem});
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start();
    if (!proc.waitForStarted(8000)) {
        *log += QStringLiteral("[%1 启动失败：%2]\n")
                    .arg(tool, QDir::toNativeSeparators(toolPath));
        return;
    }
    if (!proc.waitForFinished(qMin(timeoutMs, 120000))) {
        proc.kill();
        proc.waitForFinished(1000);
        *log += QStringLiteral("[%1 超时]\n").arg(tool);
        return;
    }
    const QString output = QString::fromLocal8Bit(proc.readAll());
    if (!output.trimmed().isEmpty()) *log += output + QLatin1Char('\n');
}

bool CompileService::logNeedsAnotherPass(const QString& log) {
    // 注意：不能叫 signals —— 那是 Qt 的宏（展开为 public）。
    static const QStringList kPassSignals = {
        QStringLiteral("Rerun to get cross-references right"),
        QStringLiteral("Rerun to get citations correct"),
        QStringLiteral("Rerun to get outlines right"),
        QStringLiteral("Label(s) may have changed"),
        QStringLiteral("There were undefined references"),
        QStringLiteral("Please (re)run Biber"),
        QStringLiteral("Please rerun LaTeX"),
        QStringLiteral("rerunfilecheck Warning"),
    };
    for (const QString& signal : kPassSignals) {
        if (log.contains(signal, Qt::CaseInsensitive)) return true;
    }
    return false;
}

CompileProgress CompileService::classifyLine(const QString& line, CompileProgress previous) {
    CompileProgress p = previous;
    p.detail = line;
    const QString lower = line.toLower();

    int percent = -1;
    static const QRegularExpression pct(QStringLiteral("(\\d{1,3})\\s*%"));
    const QRegularExpressionMatch m = pct.match(line);
    if (m.hasMatch()) percent = qBound(0, m.captured(1).toInt(), 99);

    // XeLaTeX 每输出一页打一个 [n]，这是最可靠的真实进度信号。
    static const QRegularExpression pageMark(QStringLiteral("^\\[\\d+\\]"));
    if (pageMark.match(line).hasMatch()) {
        p.stage = QStringLiteral("排版页面");
        const int base = previous.percent < 0 ? 40 : previous.percent;
        p.percent = qMin(88, base + 4);
        return p;
    }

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
    // -file-line-error 之外的经典格式：`! Undefined control sequence.` + `l.12 ...`
    static const QRegularExpression bangLine(QStringLiteral("^!\\s*(.+)$"));
    static const QRegularExpression lineRef(QStringLiteral("^l\\.(\\d+)\\s*(.*)$"));

    const auto lines = log.split(QLatin1Char('\n'));
    QString pendingBang;
    for (const QString& raw : lines) {
        const QString line = raw.trimmed();

        if (!pendingBang.isEmpty()) {
            const QRegularExpressionMatch ref = lineRef.match(line);
            if (ref.hasMatch()) {
                CompileError e;
                e.line = ref.captured(1).toInt();
                e.message = pendingBang;
                const QString context = ref.captured(2).trimmed();
                if (!context.isEmpty()) {
                    e.message += QStringLiteral("（") + context + QStringLiteral("）");
                }
                e.kind = QStringLiteral("error");
                errors.append(e);
                pendingBang.clear();
                continue;
            }
            // 下一条不是行号，仍然把错误本身记下来。
            CompileError e;
            e.message = pendingBang;
            e.kind = QStringLiteral("error");
            errors.append(e);
            pendingBang.clear();
        }

        auto m = errLine.match(line);
        if (m.hasMatch()) {
            CompileError e;
            e.file = m.captured(1);
            e.line = m.captured(2).toInt();
            e.message = m.captured(3).trimmed();
            if (e.message.startsWith(QLatin1Char('!'))) {
                e.message = e.message.mid(1).trimmed();
            }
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
            continue;
        }
        const QRegularExpressionMatch bang = bangLine.match(line);
        if (bang.hasMatch()) pendingBang = bang.captured(1).trimmed();
    }
    if (!pendingBang.isEmpty()) {
        CompileError e;
        e.message = pendingBang;
        e.kind = QStringLiteral("error");
        errors.append(e);
    }
    return errors;
}

} // namespace paper
