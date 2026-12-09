#pragma once

#include <QString>
#include <QVector>
#include <QObject>

#include <atomic>
#include <functional>
#include <memory>

namespace paper {

struct CompileError {
    QString file;
    int line = 0;
    QString message;
    QString kind = QStringLiteral("error"); // error | warning
};

struct CompileResult {
    bool ok = false;
    bool cancelled = false;      // 用户取消
    bool timedOut = false;       // 达到编译超时
    QString pdfPath;
    QString synctexPath;
    QVector<CompileError> errors;
    QString log;
    int durationMs = 0;
};

/** 引擎运行参数（6.1.2：宏包缓存、镜像与离线模式）。 */
struct CompileOptions {
    QString cacheDir;        // 空 = 引擎默认；Tectonic 通过 TECTONIC_CACHE_DIR 生效
    QString bundleUrl;       // 空 = 官方默认；否则作为 --bundle 传入
    bool offline = false;    // 仅使用本地缓存（--only-cached）
};

/** 分阶段进度：percent < 0 表示不确定进度（例如下载宏包）。 */
struct CompileProgress {
    QString stage;
    int percent = -1;
    QString detail;
};

/**
 * Tectonic 编译服务（S2）。
 * Tectonic 以独立进程调用（GPL 合规，不链接进主程序）。
 * 支持 UTF-8 中文文档、SyncTeX 生成、结构化日志解析。
 *
 * 6.1.2：改为轮询式运行进程，可流式回报「下载宏包 → 生成格式 → 编译 → 出 PDF」
 * 四个阶段，并支持中途取消。compile() 仍是同步接口，应在工作线程调用。
 */
class CompileService : public QObject {
    Q_OBJECT
public:
    using ProgressCallback = std::function<void(const CompileProgress&)>;

    explicit CompileService(QObject* parent = nullptr);

    /** 设置 tectonic.exe 路径（兼容旧调用）。 */
    void setTectonicPath(const QString& path);
    QString tectonicPath() const { return m_tectonicPath; }

    /** 6.1: 选择引擎配置档案；path 为空表示从 PATH 查找。 */
    void setEngineProfile(const QString& id, const QString& path = {});
    QString engineProfile() const { return m_engineId; }

    void setOptions(const CompileOptions& options) { m_options = options; }
    CompileOptions options() const { return m_options; }

    /** 进度回调可能在工作线程触发，调用方需自行切回 GUI 线程。 */
    void setProgressCallback(ProgressCallback callback) { m_progress = std::move(callback); }

    /** 取消标志由调用方持有，置 true 时尽快结束进程。 */
    void setCancelFlag(std::shared_ptr<std::atomic_bool> flag) { m_cancel = std::move(flag); }

    /** 同步编译（UI 应在工作线程调用）。 */
    CompileResult compile(const QString& texPath, const QString& outdir,
                          bool synctex = true, int timeoutMs = 300000);

    /** 解析编译日志为结构化错误。 */
    static QVector<CompileError> parseLog(const QString& log);

    /** 从引擎输出行推断阶段与百分比（供测试直接验证）。 */
    static CompileProgress classifyLine(const QString& line, CompileProgress previous);

    /**
     * XeLaTeX 是否需要再跑一趟（6.1.5）。
     *
     * 交叉引用、目录、参考文献在单趟编译后都会是问号；TeX 自己会在日志里
     * 要求「Rerun」，这里只认这些明确信号，避免无谓地多跑。
     */
    static bool logNeedsAnotherPass(const QString& log);

private:
    bool shouldCancel() const;
    void report(const CompileProgress& progress);

    CompileResult compileTectonic(const QString& executable, const QString& texPath,
                                  const QString& outdir, bool synctex, int timeoutMs);
    CompileResult compileXelatex(const QString& executable, const QString& texPath,
                                 const QString& outdir, bool synctex, int timeoutMs);
    /** 跑一趟 xelatex，把输出追加到 log；返回 false 表示启动失败。 */
    bool runXelatexPass(const QString& executable, const QString& texPath,
                        const QString& outdir, bool synctex, int timeoutMs, int pass,
                        QString* log, bool* cancelled, bool* timedOut, int* exitCode);
    /** 运行 biber / bibtex；失败只记录日志，不阻断后续 xelatex 趟次。 */
    void runBibliographyTool(const QString& executable, const QString& tool,
                             const QString& outdir, const QString& stem, int timeoutMs,
                             QString* log);

    QString m_tectonicPath;
    QString m_engineId = QStringLiteral("tectonic");
    QString m_enginePath;
    CompileOptions m_options;
    ProgressCallback m_progress;
    std::shared_ptr<std::atomic_bool> m_cancel;
};

} // namespace paper
