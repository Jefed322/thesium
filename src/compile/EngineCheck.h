#pragma once

#include <QString>
#include <QVector>

namespace paper {

/**
 * 引擎自检（6.1.4）。
 *
 * 实机报告 P0-3 的核心问题：Tectonic 因宏包缓存目录不可写（os error 5）直接 panic，
 * 而界面只显示「0 错误 0 警告」，用户既不知道是引擎没装、缓存不可写，还是网络不通。
 * 这里把「引擎能否工作」拆成可逐项解释、可逐项修复的检查：
 *
 *   1. 可执行文件    tectonic.exe 是否找得到
 *   2. 版本          --version 是否正常返回（能排除 DLL 缺失 / 架构不匹配）
 *   3. 宏包缓存目录  是否存在、是否可写（os error 5 的直接原因）
 *   4. 宏包缓存内容  是否已有 bundle（首次编译需联网下载约 2.8 GB）
 *   5. 网络连通性    宏包源 / 镜像的 443 端口是否可达
 *   6. 磁盘余量      缓存盘剩余空间是否够用
 *
 * gatherEngineFacts() 负责 I/O，evaluateEngine() 是纯函数，便于单测。
 */
struct EngineCheckItem {
    enum Level { Ok, Warn, Fail, Skip };

    QString id;       // binary / version / cache / bundle / network / disk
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
    QString enginePath;        // 实际找到的路径；空 = 未找到
    bool binaryFound = false;
    QString version;           // 空 = 未取得
    bool versionChecked = false;

    QString cacheDir;          // 实际生效的宏包缓存目录
    bool cacheConfigured = false;  // true = 用户在设置里指定过
    bool cacheExists = false;
    bool cacheWritable = false;
    qint64 cacheBytes = 0;
    bool cacheHasBundle = false;

    bool offline = false;
    QString mirrorUrl;

    bool networkChecked = false;
    bool networkReachable = false;

    qint64 freeBytes = -1;     // -1 = 未知
};

struct EngineCheckInput {
    QString tectonicPath;      // 配置或自动探测结果；可为裸命令名
    QString cacheDir;          // 配置值；空 = Tectonic 默认目录
    QString mirrorUrl;
    bool offline = false;
    bool checkVersion = true;
    bool checkNetwork = true;
    int timeoutMs = 4000;
};

/** 解析 `tectonic --version` 输出中的版本号；无法识别时返回空串。 */
QString parseTectonicVersion(const QString& output);

/** Tectonic 在未指定 TECTONIC_CACHE_DIR 时使用的缓存目录。 */
QString defaultTectonicCacheDir();

/** 配置为空时返回默认目录；否则原样返回（去掉尾部斜杠）。 */
QString effectiveBundleCacheDir(const QString& configured);

/** 人类可读体积，例如 1.2 GB。 */
QString humanBytes(qint64 bytes);

/** 采集事实（会启动子进程 / 建立 TCP 连接，可能阻塞数秒）。 */
EngineCheckFacts gatherEngineFacts(const EngineCheckInput& input);

/** 纯函数：把事实翻译成逐项结论。 */
EngineCheckReport evaluateEngine(const EngineCheckFacts& facts);

} // namespace paper
