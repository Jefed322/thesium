#pragma once

#include <QObject>
#include <QString>

class QProcess;

namespace paper {

/**
 * Word COM 保真复核服务：以独立进程调用 PowerShell 脚本导出 PDF，
 * 不把 Word 类型库链接进主程序，也不在本模块内嵌入 Word 实例。
 */
class WordRenderService : public QObject {
    Q_OBJECT

public:
    explicit WordRenderService(QObject* parent = nullptr);
    ~WordRenderService() override;

    bool isAvailable() const;
    /** 默认返回 powershell.exe 的绝对路径，可由 setExecutablePath 覆盖。 */
    QString executablePath() const;
    void setExecutablePath(const QString& path);

    /** 异步导出；结果通过 renderFinished 返回。 */
    void renderAsync(const QString& docxPath, const QString& pdfPath);

    /** 传给 powershell -Command 的脚本字符串，便于测试与审计。 */
    static QString exportScript();

Q_SIGNALS:
    void renderFinished(bool ok, const QString& error);

private:
    void finish(bool ok, const QString& error);

    QString m_executablePath;
    QProcess* m_process = nullptr;
    bool m_finished = false;
};

} // namespace paper
