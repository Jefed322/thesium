#include "EngineCheck.h"

#include "EngineProfile.h"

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

/** 识别 "D:/"、"C:////" 这类 Windows 盘根写法；跨平台生效，避免非 Windows 上漏判。 */
bool looksLikeWindowsDriveRoot(const QString& configured)
{
    QString path = configured.trimmed();
    if (path.size() < 3) return false;
    // 手工折叠尾部重复斜杠：QDir::cleanPath 在非 Windows 上不保留盘根语义。
    while (path.size() > 3 && (path.endsWith(QLatin1Char('/')) ||
                               path.endsWith(QLatin1Char('\\')))) {
        path.chop(1);
    }
    return path.size() == 3 && path.at(0).isLetter()
        && path.at(1) == QLatin1Char(':')
        && (path.at(2) == QLatin1Char('/') || path.at(2) == QLatin1Char('\\'));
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

qint64 directorySize(const QString& path, bool* hasBundle, bool allowHeuristic)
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
    // 「目录里有点东西」不等于「有宏包」：只在不是盘根、路径看着像缓存目录时才用启发式，
    // 否则把 D:\ 当成缓存目录会得出「已有 52 GB 宏包」这种荒谬结论。
    if (hasBundle && !*hasBundle && allowHeuristic) {
        *hasBundle = total > kBundleHeuristicBytes;
    }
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

/** 跑一次子进程并返回合并输出；超时或启动失败返回空串。 */
QString runCaptured(const QString& program, const QStringList& args, int timeoutMs)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(args);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForStarted(qMin(timeoutMs, 1500))) return QString();
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(500);
        return QString();
    }
    return QString::fromLocal8Bit(process.readAll());
}

/** 在 xelatex 同目录、PATH 里找辅助工具（biber / bibtex / kpsewhich）。 */
QString findSiblingTool(const QString& enginePath, const QString& tool)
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

bool bundleCacheConfiguredAsRoot(const QString& configured)
{
    const QString trimmed = configured.trimmed();
    if (trimmed.isEmpty()) return false;
    // 用户手填常出现 "D:\\\\"、"C://" 这类写法，先归一化再判根。
    return QDir(QDir::cleanPath(trimmed)).isRoot() || looksLikeWindowsDriveRoot(trimmed);
}

QString effectiveBundleCacheDir(const QString& configured)
{
    const QString trimmed = configured.trimmed();
    if (trimmed.isEmpty() || bundleCacheConfiguredAsRoot(trimmed)) {
        // 盘根显然不是缓存目录：既不该往里写，也不该为「已占用多少」扫整个磁盘。
        return QDir::cleanPath(defaultTectonicCacheDir());
    }
    QString dir = trimmed;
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
    facts.profile = input.engineProfile.trimmed().isEmpty() ? QStringLiteral("tectonic")
                                                           : input.engineProfile.trimmed();
    facts.engineName = facts.profile;
    facts.mirrorUrl = input.mirrorUrl.trimmed();
    facts.offline = input.offline;
    facts.cacheConfigured = !input.cacheDir.trimmed().isEmpty();
    facts.cacheConfiguredAsRoot = bundleCacheConfiguredAsRoot(input.cacheDir);
    facts.cacheDir = effectiveBundleCacheDir(input.cacheDir);

    const bool external = facts.profile != QStringLiteral("tectonic");
    QString configured = input.enginePath.trimmed();
    if (configured.isEmpty()) configured = input.tectonicPath.trimmed();
    if (configured.isEmpty() && external) configured = QStringLiteral("xelatex");

    facts.enginePath = resolveExecutable(configured);
    facts.binaryFound = !facts.enginePath.isEmpty();

    if (facts.binaryFound && input.checkVersion) {
        const QString output = runCaptured(facts.enginePath, {QStringLiteral("--version")},
                                           input.timeoutMs);
        if (external) {
            facts.version = EngineProfileResolver::parseVersion(output);
            facts.distribution = EngineProfileResolver::parseDistribution(output);
        } else {
            facts.version = parseTectonicVersion(output);
            facts.distribution = QStringLiteral("Tectonic");
        }
        facts.versionChecked = true;
    }

    if (external) {
        // XeLaTeX：宏包由发行版管理，检查「宏包库能否解析 ctexart.cls」比看缓存目录更有意义。
        facts.outputDir = input.outputDir.trimmed();
        if (!facts.outputDir.isEmpty()) {
            const QString probeDir = QDir(facts.outputDir).exists()
                                         ? facts.outputDir
                                         : nearestExistingParent(facts.outputDir);
            facts.outputDirChecked = true;
            facts.outputDirWritable = directoryWritable(probeDir);
            if (!probeDir.isEmpty()) {
                const QStorageInfo storage(probeDir);
                if (storage.isValid() && storage.isReady()) {
                    facts.freeBytes = storage.bytesAvailable();
                }
            }
        }

        facts.bibToolRequired = EngineProfileResolver::bibliographyTool(input.source);
        if (!facts.bibToolRequired.isEmpty()) {
            facts.bibToolChecked = true;
            facts.bibToolName = facts.bibToolRequired;
            facts.bibToolPath = findSiblingTool(facts.enginePath, facts.bibToolRequired);
            facts.bibToolFound = !facts.bibToolPath.isEmpty();
        }

        if (facts.binaryFound && input.checkVersion) {
            const QString kpsewhich = findSiblingTool(facts.enginePath, QStringLiteral("kpsewhich"));
            if (!kpsewhich.isEmpty()) {
                facts.packageDbChecked = true;
                const QString resolved = runCaptured(
                    kpsewhich, {QStringLiteral("ctexart.cls")}, qMax(4000, input.timeoutMs));
                facts.packageDbOk = !resolved.trimmed().isEmpty();
                facts.packageDbDetail = facts.packageDbOk ? resolved.trimmed() : QString();
            }
        }
        return facts;
    }

    const QFileInfo cacheInfo(facts.cacheDir);
    facts.cacheExists = cacheInfo.exists() && cacheInfo.isDir();
    facts.cacheWritable = directoryWritable(facts.cacheDir);
    if (facts.cacheExists) {
        bool hasBundle = false;
        facts.cacheBytes = directorySize(facts.cacheDir, &hasBundle, !facts.cacheConfiguredAsRoot);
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

namespace {

/** Tectonic 的六项检查（6.1.4 原有逻辑，文案按档案参数化）。 */
void appendTectonicItems(EngineCheckReport& report, const EngineCheckFacts& facts)
{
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
            if (facts.hasAlternative) {
                item.advice = QStringLiteral(
                    "检测到本机已安装 %1，可直接改用它编译，无需 Tectonic。")
                                  .arg(facts.alternativeName);
                item.fix = QStringLiteral("use-detected-engine");
            } else {
                item.advice = QStringLiteral(
                    "便携包应自带 tectonic.exe；若被清理，请在「设置 → 编译与引擎」"
                    "重新指定，或重新解压便携包。也可安装 TeX Live / MiKTeX 后改用本机 XeLaTeX。");
                item.fix = QStringLiteral("open-settings");
            }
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
        if (facts.cacheConfiguredAsRoot) {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("配置成了磁盘根目录，已按默认目录检查");
            item.advice = QStringLiteral(
                "把整个磁盘当作缓存目录会让占用统计失真，也可能拖慢编译。"
                "建议改回用户目录下的专用缓存目录。");
            item.fix = QStringLiteral("use-default-cache");
        } else if (!facts.cacheExists) {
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
}

/** XeLaTeX 的检查项：发行版自带宏包，不需要缓存与镜像。 */
void appendXelatexItems(EngineCheckReport& report, const EngineCheckFacts& facts)
{
    // 1. 可执行文件
    {
        EngineCheckItem item;
        item.id = QStringLiteral("binary");
        item.title = QStringLiteral("编译引擎");
        if (facts.binaryFound) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("已找到 %1")
                              .arg(QDir::toNativeSeparators(facts.enginePath));
            if (!facts.distribution.isEmpty()) {
                item.detail += QStringLiteral("（%1）").arg(facts.distribution);
            }
        } else {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("未找到 xelatex，本机 TeX 发行版可能未安装");
            item.advice = QStringLiteral(
                "安装 TeX Live 或 MiKTeX 后点「重新检测」；也可以改回内置 Tectonic。");
            if (facts.hasAlternative) {
                item.advice = QStringLiteral("检测到 %1，可一键改用它。")
                                  .arg(facts.alternativeName);
                item.fix = QStringLiteral("use-detected-engine");
            } else {
                item.fix = QStringLiteral("open-settings");
            }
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
            item.detail = QStringLiteral("xelatex 存在，但 --version 没有返回版本号");
            item.advice = QStringLiteral("发行版可能安装不完整，建议在 TeX Live Manager / "
                                         "MiKTeX Console 里做一次完整性检查。");
        } else {
            item.level = EngineCheckItem::Ok;
            item.detail = facts.distribution.isEmpty()
                              ? QStringLiteral("XeTeX %1").arg(facts.version)
                              : QStringLiteral("%1（XeTeX %2）")
                                    .arg(facts.distribution, facts.version);
        }
        report.items.append(item);
    }

    // 3. 宏包库
    {
        EngineCheckItem item;
        item.id = QStringLiteral("packages");
        item.title = QStringLiteral("TeX 宏包库");
        if (!facts.binaryFound) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("引擎未找到，跳过宏包库检测");
        } else if (!facts.packageDbChecked) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("未找到 kpsewhich，跳过宏包库检测");
        } else if (facts.packageDbOk) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("已注册 ctexart.cls，中文排版宏包齐全");
        } else {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("找不到 ctexart.cls，中文文档无法编译");
            item.advice = QStringLiteral(
                "在 TeX Live Manager 里安装 collection-langchinese，"
                "或在 MiKTeX Console 中允许自动安装缺失宏包。");
        }
        report.items.append(item);
    }

    // 4. 参考文献工具
    if (!facts.bibToolRequired.isEmpty()) {
        EngineCheckItem item;
        item.id = QStringLiteral("bib");
        item.title = QStringLiteral("参考文献工具");
        if (!facts.bibToolChecked) {
            item.level = EngineCheckItem::Skip;
            item.detail = QStringLiteral("未执行检测");
        } else if (facts.bibToolFound) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("已找到 %1：%2")
                              .arg(facts.bibToolName,
                                   QDir::toNativeSeparators(facts.bibToolPath));
        } else {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("文档用了 %1，但发行版里找不到它")
                              .arg(facts.bibToolName);
            item.advice = QStringLiteral(
                "参考文献会显示为 [?]。在 TeX Live / MiKTeX 中安装 biber 后重新检测；"
                "不使用参考文献时可忽略。");
        }
        report.items.append(item);
    }

    // 5. 输出目录
    if (facts.outputDirChecked) {
        EngineCheckItem item;
        item.id = QStringLiteral("output");
        item.title = QStringLiteral("输出目录");
        if (facts.outputDirWritable) {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("可写：%1")
                              .arg(QDir::toNativeSeparators(facts.outputDir));
        } else {
            item.level = EngineCheckItem::Fail;
            item.detail = QStringLiteral("不可写：%1")
                              .arg(QDir::toNativeSeparators(facts.outputDir));
            item.advice = QStringLiteral(
                "编译输出目录被占用或权限不足。关闭正在预览该 PDF 的阅读器，"
                "或把文档另存到用户目录后重试。");
        }
        report.items.append(item);
    }
}

} // namespace

EngineCheckReport evaluateEngine(const EngineCheckFacts& facts)
{
    EngineCheckReport report;
    if (facts.profile == QStringLiteral("xelatex")) {
        appendXelatexItems(report, facts);
    } else {
        appendTectonicItems(report, facts);
    }

    // 磁盘余量对两套检查都适用（XeLaTeX 下已在输出目录检查里取过值）。
    if (facts.freeBytes >= 0) {
        EngineCheckItem item;
        item.id = QStringLiteral("disk");
        item.title = QStringLiteral("磁盘空间");
        if (facts.freeBytes < kMinFreeBytes) {
            item.level = EngineCheckItem::Warn;
            item.detail = QStringLiteral("目标盘仅剩 %1").arg(humanBytes(facts.freeBytes));
            // 两套引擎缺空间的原因不同：Tectonic 是宏包 bundle，XeLaTeX 是中间文件。
            const bool isXelatex = facts.profile == QStringLiteral("xelatex");
            item.advice = isXelatex
                ? QStringLiteral("编译中间文件与 PDF 需要一定空间，建议清理磁盘或更换输出位置。")
                : QStringLiteral("完整宏包约需 3 GB 以上，建议清理磁盘或把缓存目录换到空间更大的盘。");
            if (!isXelatex) {
                item.fix = QStringLiteral("open-settings");
            }
        } else {
            item.level = EngineCheckItem::Ok;
            item.detail = QStringLiteral("剩余 %1").arg(humanBytes(facts.freeBytes));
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
