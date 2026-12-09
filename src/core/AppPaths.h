#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

namespace paper {

/**
 * 应用路径策略（6.1.2 起）。
 *
 * 目标：所有用户数据集中在一个用户能找到、备份工具会备份的位置：
 *   %APPDATA%\Thesium\Thesium.ini     配置
 *   %APPDATA%\Thesium\library.bib     文献库
 *   %APPDATA%\Thesium\tasks.db        任务工作台
 *   %APPDATA%\Thesium\snapshots\      自动保存快照
 *
 * 6.1.1 及更早版本把配置写进 %USERPROFILE%\AppData\LocalLow\PaperStudio\PaperStudio\，
 * 那是普通用户不会去、备份工具也不常备份的位置，目录名还是旧品牌。
 * migrateLegacy() 会在启动时把旧目录里仍然有用的数据搬过来。
 */
namespace apppaths {

/** %APPDATA%（Windows）或 XDG 配置目录。 */
inline QString roamingBase()
{
    QString base = qEnvironmentVariable("APPDATA");
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    }
    if (base.isEmpty()) base = QDir::homePath();
    return base;
}

/** 用户数据根目录：<roaming>/Thesium（不存在时创建）。 */
inline QString configDir()
{
    const QString dir = QDir(roamingBase()).absoluteFilePath(QStringLiteral("Thesium"));
    QDir().mkpath(dir);
    return dir;
}

/** 唯一配置文件。默认构造的 QSettings 也会落到这里（见 applyDefaultSettingsPath）。 */
inline QString settingsFile()
{
    return QDir(configDir()).absoluteFilePath(QStringLiteral("Thesium.ini"));
}

inline QString libraryPath()
{
    return QDir(configDir()).absoluteFilePath(QStringLiteral("library.bib"));
}

inline QString cachePath()
{
    return QDir(configDir()).absoluteFilePath(QStringLiteral("search-cache.json"));
}

inline QString taskDatabasePath()
{
    return QDir(configDir()).absoluteFilePath(QStringLiteral("tasks.db"));
}

/** 宏包缓存默认位置：与配置同盘，便于备份与迁移。 */
inline QString defaultBundleCacheDir()
{
    return QDir(configDir()).absoluteFilePath(QStringLiteral("tectonic-cache"));
}

/**
 * 让所有 `QSettings settings;` 都写进 settingsFile()。
 * 必须在创建任何 QSettings 之前调用（main() 里紧跟 QApplication 之后）。
 */
inline void applyDefaultSettingsPath()
{
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, roamingBase());
}

/** 6.1.1 及更早版本的配置目录。 */
inline QString legacyConfigDir()
{
    return QDir(QDir::homePath())
        .absoluteFilePath(QStringLiteral("AppData/LocalLow/PaperStudio/PaperStudio"));
}

namespace detail {

inline void copyTree(const QString& from, const QString& to)
{
    QDir source(from);
    if (!source.exists()) return;
    QDir().mkpath(to);
    const QFileInfoList entries = source.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& info : entries) {
        const QString target = QDir(to).absoluteFilePath(info.fileName());
        if (info.isDir()) {
            copyTree(info.absoluteFilePath(), target);
        } else if (!QFile::exists(target)) {
            QFile::copy(info.absoluteFilePath(), target);
        }
    }
}

} // namespace detail

/**
 * 把旧品牌目录里的用户数据搬到新目录。只补缺失文件，不覆盖已有内容；
 * 旧目录保留，由用户决定何时删除。
 */
inline void migrateLegacy()
{
    const QString legacy = legacyConfigDir();
    if (!QDir(legacy).exists()) return;

    const QString target = configDir();
    const QStringList files = {
        QStringLiteral("library.bib"),
        QStringLiteral("search-cache.json"),
        QStringLiteral("tasks.db"),
        QStringLiteral("session.json"),
    };
    for (const QString& name : files) {
        const QString from = QDir(legacy).absoluteFilePath(name);
        const QString to = QDir(target).absoluteFilePath(name);
        if (QFile::exists(from) && !QFile::exists(to)) {
            QFile::copy(from, to);
        }
    }
    for (const QString& sub : {QStringLiteral("snapshots"), QStringLiteral("styles"),
                               QStringLiteral("attachments")}) {
        detail::copyTree(QDir(legacy).absoluteFilePath(sub),
                         QDir(target).absoluteFilePath(sub));
    }
}

} // namespace apppaths
} // namespace paper
