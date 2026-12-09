#include "EngineCheck.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTcpSocket>
#include <QTemporaryFile>
#include <QUrl>

namespace paper {

namespace {

constexpr qint64 kMinFreeBytes = 3LL * 1024 * 1024 * 1024;   // 3 GB
constexpr qint64 kBundleHeuristicBytes = 20LL * 1024 * 1024; // 20 MB 视为已有内容

QString defaultMirrorUrl()
{
    return QStringLiteral("https://relay.fullyjustified.net/default_bundle.tar");
}

/** 目录不存在时，向上找到第一个存在的父目录，用于判断可写性与磁盘余量。 */
QString nearestExistingParent(const QString& path)
{
    QDir dir(path);
    while (!dir.exists() && !dir.isRoot()) {
        if (!dir.cdUp()) break;
    }
    return dir.exists() ? dir.absolutePath() : QString();
}

bool directoryWritable(const QString& path)
{
    if (path.isEmpty() || !QDir(path).exists()) return false;
    QTemporaryFile probe(QDir(path).absoluteFilePath(QStringLiteral(".thesium-write-test-XXXXXX")));
    if (!probe.open()) return false;
    probe.close();
    return true;
}

qint64 directorySize(const QString& path, bool* hasBundle)
{
    if (hasBundle) *hasBundle = false;
    QDir root(path);
    if (!root.exists()) return 0;

    qint64 total = 0;
    const QDir bundles(root.absoluteFilePath(QStringLiteral("bundles")));
    if (bundles.exists()) {
        const QFileInfoList entries =
            bundles.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
        for (const QFileInfo& entry : entries) {
            if (entry.fileName() == QStringLiteral("hashes")) continue;
            if (hasBundle) *hasBundle = true;
            break;
        }
    }

    QDirIterator it(path, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    if (hasBundle && !*hasBundle) *hasBundle = total > kBundleHeuristicBytes;
    return total;
}

QString resolveExecutable(const QString& configured)
{
    const QString trimmed = configured.trimmed();
    if (trimmed.isEmpty()) return QString();
    const QFileInfo info(trimmed);
    if (info.isAbsolute() || trimmed.contains(QLatin1Char('/'))
        || trimmed.contains(QLatin1Char('\\'))) {
        return info.exists() ? info.absoluteFilePath() : QString();
    }
    return QStandardPaths::findExecutable(trimmed);
}

bool tcpReachable(const QString& url, int timeoutMs)
{
    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.host().isEmpty()) return false;
    const QString scheme = parsed.scheme().toLower();
    if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) return false;
    const quint16 port = static_cast<quint16>(parsed.port(scheme == QStringLiteral("https") ? 443 : 80));

    QTcpSocket socket;
    socket.connectToHost(parsed.host(), port);
    return socket.waitForConnected(timeoutMs);
}

} // namespace

QString parseTectonicVersion(const QString& output)
{
    static const QRegularExpression re(
        QStringLiteral("Tectonic\\s+([0-9]+(?:\\.[0-9]+){1,3})"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(output);
    return match.hasMatch() ? match.captured(1) : QString();
}

QString defaultTectonicCacheDir()
{
#if defined(Q_OS_WIN)
    QString base = qEnvironmentVariable("LOCALAPPDATA");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    }
    if (base.isEmpty()) base = QDir::homePath();
    return QDir(base).absoluteFilePath(QStringLiteral("TectonicProject/Tectonic/cache"));
#elif defined(Q_OS_MACOS)
    return QDir(QDir::homePath())
        .absoluteFilePath(QStringLiteral("Library/Caches/Tectonic"));
#else
    QString base = qEnvironmentVariable("XDG_CACHE_HOME");
    if (base.isEmpty()) base = QDir::homePath() + QStringLiteral("/.cache");
    return QDir(base).absoluteFilePath(QStringLiteral("Tectonic"));
#endif
}

QString effectiveBundleCacheDir(const QString& configured)
{
    const QString trimmed = configured.trimmed();
    QString dir = trimmed.isEmpty() ? defaultTectonicCacheDir() : trimmed;
    while (dir.size() > 3 && (dir.endsWith(QLatin1Char('/')) || dir.endsWith(QLatin1Char('\\')))) {
        dir.chop(1);
    }
    return QDir::cleanPath(dir);
}

QString humanBytes(qint64 bytes)
{
    if (bytes < 0) return QStringLiteral("未知");
    const double kb = 1024.0;
    if (bytes < kb) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < kb * kb) return QStringLiteral("%1 KB").arg(bytes / kb, 0, 'f', 1);
    if (bytes < kb * kb * kb) return QStringLiteral("%1 MB").arg(bytes / (kb * kb), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (kb * kb * kb), 0, 'f', 2);
}

EngineCheckFacts gatherEngineFacts(const EngineCheckInput& input)
{
    EngineCheckFacts facts;
    facts.mirrorUrl = input.mirrorUrl.trimmed();
    facts.offline = input.offline;
    facts.cacheConfigured = !input.cacheDir.trimmed().isEmpty();
    facts.cacheDir = effectiveBundleCacheDir(input.cacheDir);

    facts.enginePath = resolveExecutable(input.tectonicPath);
    facts.binaryFound = !facts.enginePath.isEmpty();

    if (facts.binaryFound && input.checkVersion) {
        QProcess process;
        process.setProgram(facts.enginePath);
        process.setArguments({QStringLiteral("--version")});
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start();
        if (process.waitForStarted(input.timeoutMs) && process.waitForFinished(input.timeoutMs)) {
            const QString output = QString::fromLocal8Bit(process.readAll());
            facts.version = parseTectonicVersion(output);
        }
        if (process.state() != QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
        }
        facts.versionChecked = true;
    }

    const QFileInfo cacheInfo(facts.cacheDir);
    facts.cacheExists = cacheInfo.exists() && cacheInfo.isDir();
    facts.cacheWritable = directoryWritable(facts.cacheDir);
    if (facts.cacheExists) {
        bool hasBundle = false;
        facts.cacheBytes = directorySize(facts.cacheDir, &hasBundle);
        facts.cacheHasBundle = hasBundle;
    }

    if (!input.offline && input.checkNetwork) {
        const QString target = facts.mirrorUrl.isEmpty() ? defaultMirrorUrl() : facts.mirrorUrl;
        const QUrl parsed(target);
        if (parsed.isValid() && !parsed.host().isEmpty()
            && (parsed.scheme() == QStringLiteral("http")
                || parsed.scheme() == QStringLiteral("https"))) {
            facts.networkChecked = true;
            facts.networkReachable = tcpReachable(target, input.timeoutMs);
        }
    }

    const QString probeDir = facts.cacheExists ? facts.cacheDir : nearestExistingParent(facts.cacheDir);
    if (!probeDir.isEmpty()) {
        const QStorageInfo storage(probeDir);
        if (storage.isValid() && storage.isReady()) facts.freeBytes = storage.bytesAvailable();
    }
    return facts;
}

EngineCheckReport evaluateEngine(const EngineCheckFacts& facts)
{
    EngineCheckReport report;

    // 1. 可执行文件
    {
        EngineCheckItem item;
        item.id = QStringLiteral("binary");
        item.title = QStringLiteral("编译引擎");
        if (facts.binaryFound) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("已找到 %1").arg(QDir::toNativeSeparators(facts.enginePath));
        } else {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("未找到 tectonic 可执行文件，编译无法启动");
            item.advice = QStringLiteral(
                "便携包应自带 tectonic.exe；若被清理，请在「设置 → 编译与引擎」"
                "重新指定，或重新解压便携包。");
            item.fix = QStringLiteral("open-settings");
        }
        report.items.append(item);
    }

    // 2. 版本
    {
        EngineCheckItem item;
        item.id = QStringLiteral("version");
        item.title = QStringLiteral("引擎版本");
        if (!facts.binaryFound) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("引擎未找到，跳过版本检测");
        } else if (!facts.versionChecked) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("未执行版本检测");
        } else if (facts.version.isEmpty()) {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("引擎存在，但 --version 没有返回可识别的版本号");
            item.advice = QStringLiteral(
                "常见原因是缺少运行库或文件不完整。可重新解压便携包，"
                "或用命令行运行 tectonic --version 查看具体报错。");
        } else {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("Tectonic %1").arg(facts.version);
        }
        report.items.append(item);
    }

    // 3. 缓存目录
    {
        EngineCheckItem item;
        item.id = QStringLiteral("cache");
        item.title = QStringLiteral("宏包缓存目录");
        if (!facts.cacheExists) {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("目录尚未创建：%1")
                              .arg(QDir::toNativeSeparators(facts.cacheDir));
            item.advice = QStringLiteral("首次编译会自动创建；也可以现在创建，提前排除权限问题。");
            item.fix = QStringLiteral("create-cache");
        } else if (!facts.cacheWritable) {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("目录存在但不可写：%1")
                              .arg(QDir::toNativeSeparators(facts.cacheDir));
            item.advice = QStringLiteral(
                "这正是「拒绝访问 / os error 5」的典型原因。建议改用用户目录下的缓存目录。");
            item.fix = QStringLiteral("use-default-cache");
        } else {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("可写：%1（已占用 %2）")
                              .arg(QDir::toNativeSeparators(facts.cacheDir), humanBytes(facts.cacheBytes));
        }
        report.items.append(item);
    }

    // 4. 宏包缓存内容
    {
        EngineCheckItem item;
        item.id = QStringLiteral("bundle");
        item.title = QStringLiteral("LaTeX 宏包");
        if (facts.cacheHasBundle) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("本地已有宏包缓存（%1），可离线编译")
                              .arg(humanBytes(facts.cacheBytes));
        } else if (facts.offline) {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("已开启「仅使用本地缓存」，但本地没有宏包");
            item.advice = QStringLiteral(
                "关闭「仅使用本地缓存」后重新编译，让引擎先下载一次宏包。");
            item.fix = QStringLiteral("disable-offline");
        } else {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("本地没有宏包缓存，首次编译需联网下载（约 2.8 GB）");
            item.advice = QStringLiteral(
                "可点击「预下载宏包」提前完成下载；网络较慢时建议在设置里配置国内镜像。");
            item.fix = QStringLiteral("predownload");
        }
        report.items.append(item);
    }

    // 5. 网络
    {
        EngineCheckItem item;
        item.id = QStringLiteral("network");
        item.title = QStringLiteral("宏包源连接");
        if (facts.offline) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("离线模式，不检测网络");
        } else if (!facts.networkChecked) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("未执行网络检测");
        } else if (facts.networkReachable) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("可连接 %1")
                              .arg(facts.mirrorUrl.isEmpty() ? QStringLiteral("官方宏包源")
                                                             : facts.mirrorUrl);
        } else {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("无法连接宏包源，首次下载可能失败");
            item.advice = QStringLiteral(
                "检查代理 / 防火墙，或在「设置 → 编译与引擎」填写可用的镜像地址。");
            item.fix = QStringLiteral("open-settings");
        }
        report.items.append(item);
    }

    // 6. 磁盘余量
    if (facts.freeBytes >= 0) {
        EngineCheckItem item;
        item.id = QStringLiteral("disk");
        item.title = QStringLiteral("磁盘空间");
        if (facts.freeBytes < kMinFreeBytes) {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("缓存盘仅剩 %1").arg(humanBytes(facts.freeBytes));
            item.advice = QStringLiteral("完整宏包约需 3 GB 以上，建议清理磁盘或把缓存目录换到空间更大的盘。");
            item.fix = QStringLiteral("open-settings");
        } else {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("缓存盘剩余 %1").arg(humanBytes(facts.freeBytes));
        }
        report.items.append(item);
    }

    return report;
}

bool EngineCheckReport::hasBlocking() const
{
    for (const EngineCheckItem& item : items) {
        if (item.level == EngineCheckItem::Fail) return true;
    }
    return false;
}

bool EngineCheckReport::allOk() const
{
    for (const EngineCheckItem& item : items) {
        if (item.level != EngineCheckItem::Ok && item.level != EngineCheckItem::Skip) return false;
    }
    return true;
}

int EngineCheckReport::countOf(EngineCheckItem::Level level) const
{
    int n = 0;
    for (const EngineCheckItem& item : items) {
        if (item.level == level) ++n;
    }
    return n;
}

QString EngineCheckReport::headline() const
{
    if (hasBlocking()) {
        return QStringLiteral("引擎未就绪：先修复标记为「失败」的项目，再编译。");
    }
    const int warns = countOf(EngineCheckItem::Warn);
    if (warns > 0) {
        return QStringLiteral("引擎可用，但有 %1 项需要注意。").arg(warns);
    }
    return QStringLiteral("引擎就绪，可以编译。");
}

} // namespace paper
