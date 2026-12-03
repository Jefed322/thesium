#include "WordRenderService.h"

#include "RenderTier.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace paper {

namespace {

// docx / pdf 路径通过 $args 传入，避免把用户路径拼进脚本造成引号注入。
const char* const kExportScript =
    "& {\n"
    "$ErrorActionPreference = 'Stop'\n"
    "$docx = $args[0]\n"
    "$pdf = $args[1]\n"
    "$word = $null\n"
    "$doc = $null\n"
    "try {\n"
    "  $word = New-Object -ComObject Word.Application\n"
    "  $word.Visible = $false\n"
    "  $word.DisplayAlerts = 0\n"
    "  $doc = $word.Documents.Open($docx, $false, $true)\n"
    "  $doc.SaveAs([ref]$pdf, [ref]17)\n"
    "} finally {\n"
    "  if ($doc -ne $null) { $doc.Close([ref]$false) | Out-Null }\n"
    "  if ($word -ne $null) { $word.Quit() | Out-Null }\n"
    "}\n"
    "}\n";

} // namespace

WordRenderService::WordRenderService(QObject* parent) : QObject(parent) {}

WordRenderService::~WordRenderService() {
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(1000);
        delete m_process;
        m_process = nullptr;
    }
}

QString WordRenderService::exportScript() {
    return QString::fromLatin1(kExportScript);
}

QString WordRenderService::executablePath() const {
    if (!m_executablePath.isEmpty()) return m_executablePath;
#ifdef Q_OS_WIN
    const RenderTools tools = detectRenderTools();
    return tools.powerShellPath;
#else
    return QString();
#endif
}

void WordRenderService::setExecutablePath(const QString& path) {
    m_executablePath = path.trimmed();
}

bool WordRenderService::isAvailable() const {
    if (executablePath().isEmpty()) return false;
#ifdef Q_OS_WIN
    // COM 部分只在 Windows 分支探测，非 Windows 构建不会引用注册表 API。
    return detectRenderTools().wordComDetected;
#else
    return false;
#endif
}

void WordRenderService::finish(bool ok, const QString& error) {
    if (m_finished) return;
    m_finished = true;
    Q_EMIT renderFinished(ok, error);
}

void WordRenderService::renderAsync(const QString& docxPath,
                                    const QString& pdfPath) {
    if (m_process && m_process->state() != QProcess::NotRunning) {
        // 同时只允许一个导出任务，避免覆盖进程指针。
        finish(false, QStringLiteral("another render is still running"));
        return;
    }
    if (m_process) {
        m_process->deleteLater();
        m_process = nullptr;
    }
    m_finished = false;

    const QString exe = executablePath();
    if (exe.isEmpty() || docxPath.isEmpty() || pdfPath.isEmpty()) {
        finish(false, QStringLiteral("Word or PowerShell is not available"));
        return;
    }
    if (!QFileInfo::exists(docxPath)) {
        finish(false, QStringLiteral("docx file does not exist"));
        return;
    }
    QDir().mkpath(QFileInfo(pdfPath).absolutePath());

    QStringList args;
    args << QStringLiteral("-NoProfile")
         << QStringLiteral("-NonInteractive")
         << QStringLiteral("-ExecutionPolicy")
         << QStringLiteral("Bypass")
         << QStringLiteral("-Command")
         << exportScript()
         << docxPath
         << pdfPath;

    m_process = new QProcess(this);
    connect(m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    finish(false, QStringLiteral("failed to start PowerShell"));
                }
            });
    connect(m_process,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, pdfPath](int exitCode, QProcess::ExitStatus status) {
                const QString errorText = QString::fromLocal8Bit(
                    m_process->readAllStandardError()).trimmed();
                const bool ok = status == QProcess::NormalExit && exitCode == 0 &&
                                QFileInfo::exists(pdfPath);
                finish(ok, ok ? QString() :
                       (errorText.isEmpty() ? QStringLiteral("Word export failed")
                                            : errorText));
                if (m_process) {
                    m_process->deleteLater();
                    m_process = nullptr;
                }
            });

    m_process->start(exe, args);
}

} // namespace paper
