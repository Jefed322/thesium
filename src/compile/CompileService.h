#pragma once

#include <QString>
#include <QVector>
#include <QObject>

namespace paper {

struct CompileError {
    QString file;
    int line = 0;
    QString message;
    QString kind = QStringLiteral("error"); // error | warning
};

struct CompileResult {
    bool ok = false;
    QString pdfPath;
    QString synctexPath;
    QVector<CompileError> errors;
    QString log;
    int durationMs = 0;
};

/**
 * Tectonic 编译服务（S2）。
 * Tectonic 以独立进程调用（GPL 合规，不链接进主程序）。
 * 支持 UTF-8 中文文档、SyncTeX 生成、结构化日志解析。
 */
class CompileService : public QObject {
    Q_OBJECT
public:
    explicit CompileService(QObject* parent = nullptr);

    /** 设置 tectonic.exe 路径。 */
    void setTectonicPath(const QString& path);
    QString tectonicPath() const { return m_tectonicPath; }

    /** 同步编译（UI 应在工作线程调用）。 */
    CompileResult compile(const QString& texPath, const QString& outdir,
                          bool synctex = true, int timeoutMs = 300000);

    /** 解析编译日志为结构化错误。 */
    static QVector<CompileError> parseLog(const QString& log);

private:
    QString m_tectonicPath;
};

} // namespace paper
