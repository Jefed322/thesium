#pragma once

#include <QString>
#include <QVector>

namespace paper {

/**
 * 引擎自检（6.1.4 / 6.1.5）。
 *
 * 实机报告 P0-3 的核心问题：引擎起不来时，界面只显示「0 错误 0 警告」，
 * 用户既不知道是引擎没装、缓存不可写，还是网络不通。
 * 这里把「引擎能否工作」拆成可逐项解释、可逐项修复的检查。
 *
 * 6.1.5 起按当前引擎档案分两套检查：
 *   Tectonic：可执行文件 / 版本 / 宏包缓存目录 / 宏包内容 / 宏包源 / 磁盘
 *   XeLaTeX ：可执行文件 / 版本 / TeX 宏包库（ctexart.cls）/ 参考文献工具 / 磁盘
 *
 * gatherEngineFacts() 负责 I/O，evaluateEngine() 是纯函数，便于单测。
 */
struct EngineCheckItem {
    enum Level { Ok, Warn, Fail, Skip };

    QString id;       // binary / version / cache / bundle / network / disk / packages / bib
    QString title;
    Level level = Ok;
    QString detail;   // 现状（面向用户，不出现内部路径以外的术语）
    QString advice;   // 建议动作
    QString fix;      // 可一键执行的修复 id；空 = 只能人工处理
};

struct EngineCheckReport {
    QVector<EngineCheckItem> items;

    bool hasBlocking() const;
    bool allOk() const;
    int countOf(EngineCheckItem::Level level) const;
    /** 一句话结论，直接显示在自检窗口标题下与状态栏。 */
    QString headline() const;
};

/** 自检所需的全部事实（由 gatherEngineFacts 采集，或测试直接构造）。 */
struct EngineCheckFacts {
    QString profile = QStringLiteral("tectonic");  // tectonic / xelatex
    QString engineName;        // tectonic / xelatex（用于文案）
    QString enginePath;        // 实际找到的路径；空 = 未找到
    bool binaryFound = false;
    QString version;           // 空 = 未取得
    QString distribution;      // TeX Live 2024 / MiKTeX 24.1
    bool versionChecked = false;

    QString cacheDir;          // 实际生效的宏包缓存目录
    bool cacheConfigured = false;  // true = 用户在设置里指定过
    bool cacheConfiguredAsRoot = false;  // 指定成了盘根（D:\），已按默认目录检查
    bool cacheExists = false;
    bool cacheWritable = false;
    qint64 cacheBytes = 0;
    bool cacheHasBundle = false;

    bool offline = false;
    QString mirrorUrl;

    bool networkChecked = false;
    bool networkReachable = false;

    qint64 freeBytes = -1;     // -1 = 未知

    // ---- XeLaTeX 专属（6.1.5）----
    QString outputDir;             // 编译输出目录（检查可写性与余量）
    bool outputDirChecked = false;
    bool outputDirWritable = false;

    bool packageDbChecked = false;
    bool packageDbOk = false;
    QString packageDbDetail;       // ctexart.cls 的解析结果

    bool bibToolChecked = false;
    bool bibToolFound = false;
    QString bibToolName;           // biber / bibtex
    QString bibToolPath;
    QString bibToolRequired;       // 工程实际需要的工具；空 = 未使用参考文献

    // ---- 备选引擎（一键切换到本机 TeX）----
    bool hasAlternative = false;
    QString alternativeProfile;
    QString alternativePath;
    QString alternativeName;       // TeX Live 2024 3.14…（XeLaTeX）
};

struct EngineCheckInput {
    QString engineProfile = QStringLiteral("tectonic");
    QString enginePath;        // 配置或自动探测结果；可为裸命令名
    QString tectonicPath;      // 兼容 6.1.4 调用点
    QString cacheDir;          // 配置值；空 = Tectonic 默认目录
    QString mirrorUrl;
    QString outputDir;         // XeLaTeX 输出目录；空 = 不检查
    QString source;            // 当前源码，用于判断是否需要 biber/bibtex
    bool offline = false;
    bool checkVersion = true;
    bool checkNetwork = true;
    int timeoutMs = 4000;
};

/** 解析 `tectonic --version` 输出中的版本号；无法识别时返回空串。 */
QString parseTectonicVersion(const QString& output);

/** Tectonic 在未指定 TECTONIC_CACHE_DIR 时使用的缓存目录。 */
QString defaultTectonicCacheDir();

/** 配置为空时返回默认目录；配置成盘根（D:\）时同样回退默认，避免整盘扫描。 */
QString effectiveBundleCacheDir(const QString& configured);

/** 配置的缓存目录是否就是盘根（D:\ 这类明显误填）。 */
bool bundleCacheConfiguredAsRoot(const QString& configured);

/** 人类可读体积，例如 1.2 GB。 */
QString humanBytes(qint64 bytes);

/** 采集事实（会启动子进程 / 建立 TCP 连接，可能阻塞数秒）。 */
EngineCheckFacts gatherEngineFacts(const EngineCheckInput& input);

/** 纯函数：把事实翻译成逐项结论。 */
EngineCheckReport evaluateEngine(const EngineCheckFacts& facts);

} // namespace paper
