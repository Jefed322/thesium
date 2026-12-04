#include "EngineProfile.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace paper {

QList<EngineProfile> EngineProfileResolver::defaults() {
    return {
        {QStringLiteral("tectonic"), QStringLiteral("Tectonic（内置默认）"),
         QStringLiteral("tectonic"), QStringLiteral("单文件、自动下载宏包的现代 TeX 引擎")},
        {QStringLiteral("xelatex"), QStringLiteral("外部 XeLaTeX"),
         QStringLiteral("xelatex"), QStringLiteral("使用本机 TeX Live / MiKTeX 安装")},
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
        args << QStringLiteral("-interaction=nonstopmode");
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

} // namespace paper
