#include "LibreOfficeRenderService.h"

#include "RenderTier.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace paper {

LibreOfficeRenderService::LibreOfficeRenderService(QObject* parent)
    : QObject(parent) {}

LibreOfficeRenderService::~LibreOfficeRenderService() {
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(1000);
        delete m_process;
        m_process = nullptr;
    }
}

QString LibreOfficeRenderService::executablePath() const {
    if (!m_executablePath.isEmpty()) return m_executablePath;
    return detectRenderTools().libreOfficePath;
}

void LibreOfficeRenderService::setExecutablePath(const QString& path) {
    m_executablePath = path.trimmed();
}

bool LibreOfficeRenderService::isAvailable() const {
    return !executablePath().isEmpty();
}

void LibreOfficeRenderService::finish(bool ok, const QString& error) {
    if (m_finished) return;
    m_finished = true;
    Q_EMIT renderFinished(ok, error);
}

void LibreOfficeRenderService::renderAsync(const QString& docxPath,
                                           const QString& pdfPath) {
    if (m_process && m_process->state() != QProcess::NotRunning) {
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
        finish(false, QStringLiteral("LibreOffice is not available"));
        return;
    }
    if (!QFileInfo::exists(docxPath)) {
        finish(false, QStringLiteral("docx file does not exist"));
        return;
    }

    const QString outDir = QFileInfo(pdfPath).absolutePath();
    if (!QDir().mkpath(outDir)) {
        finish(false, QStringLiteral("cannot create output directory"));
        return;
    }
    const QString produced = QDir(outDir).filePath(
        QFileInfo(docxPath).completeBaseName() + QStringLiteral(".pdf"));

    QStringList args;
    args << QStringLiteral("--headless")
         << QStringLiteral("--convert-to")
         << QStringLiteral("pdf:writer_pdf_Export")
         << QStringLiteral("--outdir")
         << outDir
         << docxPath;

    m_process = new QProcess(this);
    connect(m_process, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
                if (error == QProcess::FailedToStart) {
                    finish(false, QStringLiteral("failed to start soffice"));
                }
            });
    connect(m_process,
            QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, produced, pdfPath](int exitCode,
                                            QProcess::ExitStatus status) {
                bool ok = status == QProcess::NormalExit && exitCode == 0 &&
                          QFileInfo::exists(produced);
                QString error;
                if (ok && produced != pdfPath) {
                    if (QFileInfo::exists(pdfPath) && !QFile::remove(pdfPath)) {
                        ok = false;
                        error = QStringLiteral("cannot replace existing pdf");
                    } else if (!QFile::rename(produced, pdfPath)) {
                        ok = false;
                        error = QStringLiteral("cannot rename produced pdf");
                    }
                }
                if (!ok && error.isEmpty()) {
                    const QString errorText = QString::fromLocal8Bit(
                        m_process->readAllStandardError()).trimmed();
                    error = errorText.isEmpty() ? QStringLiteral("LibreOffice export failed")
                                                : errorText;
                }
                finish(ok, error);
                if (m_process) {
                    m_process->deleteLater();
                    m_process = nullptr;
                }
            });

    m_process->start(exe, args);
}

} // namespace paper
