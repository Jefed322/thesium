#pragma once

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

namespace paper {

/** 保真分档：Exact=Word COM 原样导出，Approx=LibreOffice，Compat=内置近似预览。 */
enum class RenderTier { Exact, Approx, Compat };

/** 探测到的外部工具路径与可用性，供服务类与 UI 复用。 */
struct RenderTools {
    QString powerShellPath;
    QString wordComProbe;      // 用于探测 COM 注册的注册表键
    QString libreOfficePath;
    bool wordComDetected = false;
    bool libreOfficeDetected = false;
};

inline QString tierName(RenderTier tier) {
    switch (tier) {
    case RenderTier::Exact: return QStringLiteral("Exact");
    case RenderTier::Approx: return QStringLiteral("Approx");
    case RenderTier::Compat:
    default: return QStringLiteral("Compat");
    }
}

inline QString tierDescription(RenderTier tier) {
    switch (tier) {
    case RenderTier::Exact:
        return QStringLiteral("Microsoft Word COM exact export");
    case RenderTier::Approx:
        return QStringLiteral("LibreOffice headless approximation");
    case RenderTier::Compat:
    default:
        return QStringLiteral("Built-in compatible preview");
    }
}

/** 读取环境中的可用工具；不启动进程，只做路径与注册表探测。 */
inline RenderTools detectRenderTools() {
    RenderTools tools;

#ifdef Q_OS_WIN
    tools.powerShellPath =
        QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
    if (tools.powerShellPath.isEmpty()) {
        const QString fallback = QStringLiteral(
            "C:/Windows/System32/WindowsPowerShell/v1.0/powershell.exe");
        if (QFileInfo::exists(fallback)) tools.powerShellPath = fallback;
    }

    tools.wordComProbe = QStringLiteral(
        "HKEY_CLASSES_ROOT\\Word.Application\\CLSID");
    QSettings probe(tools.wordComProbe, QSettings::NativeFormat);
    tools.wordComDetected = probe.status() == QSettings::NoError &&
                            (!probe.childKeys().isEmpty() ||
                             probe.contains(QStringLiteral(".")));

    QString lo = QStandardPaths::findExecutable(QStringLiteral("soffice.exe"));
    if (lo.isEmpty()) {
        const QStringList candidates = {
            QStringLiteral("C:/Program Files/LibreOffice/program/soffice.exe"),
            QStringLiteral("C:/Program Files (x86)/LibreOffice/program/soffice.exe")
        };
        for (const QString& candidate : candidates) {
            if (QFileInfo::exists(candidate)) {
                lo = candidate;
                break;
            }
        }
    }
    tools.libreOfficePath = lo;
#else
    tools.libreOfficePath =
        QStandardPaths::findExecutable(QStringLiteral("soffice"));
    if (tools.libreOfficePath.isEmpty()) {
        tools.libreOfficePath =
            QStandardPaths::findExecutable(QStringLiteral("libreoffice"));
    }
#endif

    tools.libreOfficeDetected = !tools.libreOfficePath.isEmpty();
    return tools;
}

/** Windows 上检测到 Word COM -> Exact；否则 LibreOffice -> Approx；再否则 Compat。 */
inline RenderTier tierFromEnvironment(const RenderTools& tools) {
    if (tools.wordComDetected) return RenderTier::Exact;
    if (tools.libreOfficeDetected) return RenderTier::Approx;
    return RenderTier::Compat;
}

inline RenderTier tierFromEnvironment() {
    return tierFromEnvironment(detectRenderTools());
}

} // namespace paper
