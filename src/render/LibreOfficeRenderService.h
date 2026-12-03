#pragma once

#include <QObject>
#include <QString>

class QProcess;

namespace paper {

/**
 * LibreOffice 保真复核服务：soffice --headless --convert-to pdf，
 * 独立进程运行，结果PDF 重命名为调用方指定的 pdfPath。
 */
class LibreOfficeRenderService : public QObject {
    Q_OBJECT

public:
    explicit LibreOfficeRenderService(QObject* parent = nullptr);
    ~LibreOfficeRenderService() override;

    bool isAvailable() const;
    /** soffice 可执行文件路径，可由 setExecutablePath 覆盖。 */
    QString executablePath() const;
    void setExecutablePath(const QString& path);

    void renderAsync(const QString& docxPath, const QString& pdfPath);

Q_SIGNALS:
    void renderFinished(bool ok, const QString& error);

private:
    void finish(bool ok, const QString& error);

    QString m_executablePath;
    QProcess* m_process = nullptr;
    bool m_finished = false;
};

} // namespace paper
