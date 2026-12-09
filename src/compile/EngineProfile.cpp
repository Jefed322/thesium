#include "EngineProfile.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace paper {

namespace {

QStringList yearDirs(const QString& root)
{
    QDir dir(root);
    if (!dir.exists()) return {};
    QStringList out;
    const QStringList entries = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& entry : entries) {
        // 只认 4 位年份目录，避免把 bin/ 之类误当发行版根。
        if (entry.size() == 4 && entry.at(0).isDigit()) out << dir.absoluteFilePath(entry);
    }
    return out;
}

QStringList appendUnique(QStringList list, const QString& path)
{
    if (path.trimmed().isEmpty()) return list;
    const QString clean = QDir::cleanPath(path);
    for (const QString& existing : list) {
        if (QDir::cleanPath(existing).compare(clean, Qt::CaseInsensitive) == 0) return list;
    }
    list << clean;
    return list;
}

/** 跑一次 `--version`；失败返回空串，绝不阻塞超过 timeoutMs。 */
QString probeVersion(const QString& executable, int timeoutMs)
{
    QProcess proc;
    proc.setProgram(executable);
    proc.setArguments({QStringLiteral("--version")});
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start();
    if (!proc.waitForStarted(qMin(timeoutMs, 1500))) return QString();
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        return QString();
    }
    return QString::fromLocal8Bit(proc.readAll());
}

} // namespace

QString InstalledEngine::displayName() const
{
    QString base = distribution;
    if (base.isEmpty()) {
        base = profileId == QStringLiteral("xelatex") ? QStringLiteral("XeLaTeX")
                                                      : QStringLiteral("Tectonic");
    }
    if (!version.isEmpty()) base += QStringLiteral(" ") + version;
    if (profileId == QStringLiteral("xelatex")) base += QStringLiteral("（XeLaTeX）");
    return base;
}

QList<EngineProfile> EngineProfileResolver::defaults() {
    return {
        {QStringLiteral("tectonic"), QStringLiteral("Tectonic（内置默认）"),
         QStringLiteral("tectonic"), QStringLiteral("单文件、自动下载宏包的现代 TeX 引擎")},
        {QStringLiteral("xelatex"), QStringLiteral("本机 XeLaTeX"),
         QStringLiteral("xelatex"), QStringLiteral("使用本机已装的 TeX Live / MiKTeX")},
    };
}

EngineProfile EngineProfileResolver::resolve(const QString& id, const QString& enginePath) {
    for (const EngineProfile& profile : defaults()) {
        if (profile.id != id) continue;
        EngineProfile result = profile;
        if (!enginePath.trimmed().isEmpty()) result.executable = enginePath.trimmed();
        return result;
    }
    EngineProfile fallback = defaults().first();
    if (!enginePath.trimmed().isEmpty()) fallback.executable = enginePath.trimmed();
    return fallback;
}

QStringList EngineProfileResolver::buildArgs(const QString& id, const QString& texPath,
                                             const QString& outdir, bool synctex) {
    const EngineProfile profile = resolve(id);
    QStringList args;
    if (profile.id == QStringLiteral("xelatex")) {
        // -file-line-error 让错误统一成 `file:line: message`，与 parseLog 的正则对齐；
        // 否则 XeTeX 用 `! ...` + `l.NN` 两行格式，定位会丢。
        args << QStringLiteral("-interaction=nonstopmode");
        args << QStringLiteral("-file-line-error");
        if (synctex) args << QStringLiteral("-synctex=1");
        args << QStringLiteral("-output-directory") << outdir << texPath;
    } else {
        args << QStringLiteral("-X") << QStringLiteral("compile");
        if (synctex) args << QStringLiteral("--synctex");
        args << QStringLiteral("--outdir") << outdir << texPath;
    }
    return args;
}

QByteArray EngineProfileResolver::encodeSource(const QString& source,
                                               const QString& encoding) {
    if (encoding == QStringLiteral("GB18030") || encoding == QStringLiteral("GBK")) {
#ifdef Q_OS_WIN
        const int size = WideCharToMultiByte(936, 0, reinterpret_cast<const wchar_t*>(
                                                        source.utf16()), source.size(),
                                             nullptr, 0, nullptr, nullptr);
        if (size > 0) {
            QByteArray out(size, Qt::Uninitialized);
            WideCharToMultiByte(936, 0, reinterpret_cast<const wchar_t*>(source.utf16()),
                                source.size(), out.data(), size, nullptr, nullptr);
            return out;
        }
#endif
    }
    return source.toUtf8();
}

QStringList EngineProfileResolver::xelatexCandidates()
{
    QStringList list;

    const QString fromPath = QStandardPaths::findExecutable(QStringLiteral("xelatex"));
    list = appendUnique(list, fromPath);

#if defined(Q_OS_WIN)
    const QString exe = QStringLiteral("/xelatex.exe");
    // TeX Live：默认装在 C:\texlive\<year>，也允许装在别的盘。
    QStringList texliveRoots;
    const QString envRoot = qEnvironmentVariable("TEXLIVE_HOME");
    if (!envRoot.isEmpty()) texliveRoots << envRoot;
    for (const char* drive : {"C:/", "D:/", "E:/"}) {
        texliveRoots << QString::fromLatin1(drive) + QStringLiteral("texlive");
    }
    for (const QString& root : texliveRoots) {
        for (const QString& year : yearDirs(root)) {
            list = appendUnique(list, year + QStringLiteral("/bin/windows") + exe);
            list = appendUnique(list, year + QStringLiteral("/bin/win32") + exe);
        }
    }

    // MiKTeX：用户级与机器级两种安装位置。
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        const QString base = localAppData + QStringLiteral("/Programs/MiKTeX/miktex/bin");
        list = appendUnique(list, base + QStringLiteral("/x64") + exe);
        list = appendUnique(list, base + exe);
    }
    const QString programFiles = qEnvironmentVariable("ProgramFiles");
    if (!programFiles.isEmpty()) {
        for (const QString& dir : {QStringLiteral("/MiKTeX/miktex/bin/x64"),
                                   QStringLiteral("/MiKTeX/miktex/bin"),
                                   QStringLiteral("/MiKTeX 2.9/miktex/bin/x64")}) {
            list = appendUnique(list, programFiles + dir + exe);
        }
    }
    const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)");
    if (!programFilesX86.isEmpty()) {
        list = appendUnique(list,
                            programFilesX86 + QStringLiteral("/MiKTeX/miktex/bin/x64") + exe);
    }
#elif defined(Q_OS_MACOS)
    list = appendUnique(list, QStringLiteral("/Library/TeX/texbin/xelatex"));
    list = appendUnique(list, QStringLiteral("/opt/homebrew/bin/xelatex"));
    list = appendUnique(list, QStringLiteral("/usr/local/bin/xelatex"));
    for (const QString& year : yearDirs(QStringLiteral("/usr/local/texlive"))) {
        QDir bin(year + QStringLiteral("/bin"));
        const QStringList archs = bin.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& arch : archs) {
            list = appendUnique(list, bin.absoluteFilePath(arch + QStringLiteral("/xelatex")));
        }
    }
#else
    list = appendUnique(list, QStringLiteral("/usr/bin/xelatex"));
    list = appendUnique(list, QStringLiteral("/usr/local/bin/xelatex"));
    for (const QString& year : yearDirs(QStringLiteral("/usr/local/texlive"))) {
        QDir bin(year + QStringLiteral("/bin"));
        const QStringList archs = bin.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& arch : archs) {
            list = appendUnique(list, bin.absoluteFilePath(arch + QStringLiteral("/xelatex")));
        }
    }
#endif
    return list;
}

QStringList EngineProfileResolver::tectonicCandidates()
{
    QStringList list;
    list = appendUnique(list, QStandardPaths::findExecutable(QStringLiteral("tectonic")));

    const QString appDir = QCoreApplication::applicationDirPath();
#if defined(Q_OS_WIN)
    const QString bundled = QStringLiteral("/tools/tectonic/msvc/tectonic.exe");
#else
    const QString bundled = QStringLiteral("/tools/tectonic/bin/tectonic");
#endif
    for (const QString& prefix : {QStringLiteral("/../../"), QStringLiteral("/../"),
                                  QStringLiteral("/")}) {
        list = appendUnique(list, appDir + prefix + bundled);
    }

    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        list = appendUnique(list, localAppData + QStringLiteral("/Programs/tectonic/tectonic.exe"));
    }
    const QString userProfile = qEnvironmentVariable("USERPROFILE");
    if (!userProfile.isEmpty()) {
        list = appendUnique(list, userProfile + QStringLiteral("/scoop/shims/tectonic.exe"));
    }
    return list;
}

QString EngineProfileResolver::parseVersion(const QString& versionOutput)
{
    static const QRegularExpression re(
        QStringLiteral("(?:Tectonic|XeTeX|MiKTeX-XeTeX|pdfTeX|LuaHBTeX)\\s+"
                       "([0-9][0-9A-Za-z.\\-]*)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(versionOutput);
    return match.hasMatch() ? match.captured(1) : QString();
}

QString EngineProfileResolver::parseDistribution(const QString& versionOutput)
{
    static const QRegularExpression texlive(QStringLiteral("TeX\\s*Live\\s*([0-9]{4})"),
                                            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch live = texlive.match(versionOutput);
    if (live.hasMatch()) return QStringLiteral("TeX Live ") + live.captured(1);

    static const QRegularExpression miktex(QStringLiteral("MiKTeX[\\s\\-]*([0-9][0-9.]*)"),
                                           QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch mik = miktex.match(versionOutput);
    if (mik.hasMatch()) {
        QString version = mik.captured(1);
        while (version.endsWith(QLatin1Char('.'))) version.chop(1);
        return QStringLiteral("MiKTeX ") + version;
    }

    if (versionOutput.contains(QStringLiteral("Tectonic"), Qt::CaseInsensitive)) {
        return QStringLiteral("Tectonic");
    }
    return QString();
}

QList<InstalledEngine> EngineProfileResolver::detectInstalledEngines(int versionTimeoutMs)
{
    QList<InstalledEngine> result;
    QSet<QString> seen;

    const auto probe = [&](const QStringList& candidates, const QString& profileId) {
        for (const QString& candidate : candidates) {
            const QFileInfo info(candidate);
            if (!info.exists() || !info.isFile()) continue;
            const QString key = info.absoluteFilePath().toLower();
            if (seen.contains(key)) continue;
            seen.insert(key);

            const QString output = probeVersion(info.absoluteFilePath(), versionTimeoutMs);
            // 跑不起来（缺 DLL / 架构不符）的不要推荐给用户。
            if (output.trimmed().isEmpty()) continue;

            InstalledEngine engine;
            engine.profileId = profileId;
            engine.path = info.absoluteFilePath();
            engine.version = parseVersion(output);
            engine.distribution = parseDistribution(output);
            result.append(engine);
        }
    };

    // 本机发行版优先：用户装过 TeX Live / MiKTeX 时，通常比内置 Tectonic 更快。
    probe(xelatexCandidates(), QStringLiteral("xelatex"));
    probe(tectonicCandidates(), QStringLiteral("tectonic"));
    return result;
}

QString EngineProfileResolver::bibliographyTool(const QString& source)
{
    if (source.contains(QStringLiteral("\\addbibresource"))
        || source.contains(QStringLiteral("biblatex"))) {
        return QStringLiteral("biber");
    }
    if (source.contains(QStringLiteral("\\bibliography"))
        || source.contains(QStringLiteral("\\bibliographystyle"))
        || source.contains(QStringLiteral("\\citep"))
        || source.contains(QStringLiteral("\\citet"))
        || source.contains(QStringLiteral("\\cite"))) {
        return QStringLiteral("bibtex");
    }
    return QString();
}

} // namespace paper
