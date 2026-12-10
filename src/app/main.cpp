#include <QApplication>
#include <QCoreApplication>
#include <QFileInfo>
#include <QIcon>
#include <QStringList>

#include "AppPaths.h"
#include "AppSettings.h"
#include "MainWindow.h"
#include "ui/Theme.h"

#ifndef THESIUM_VERSION
#define THESIUM_VERSION "0.0.0"
#endif

namespace {

/** 从命令行参数里挑出第一个真实存在的文件（文件关联双击时通常只有这一个参数）。 */
QString initialFileFromArguments() {
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString candidate = args.at(i);
        if (candidate.startsWith(QLatin1Char('-'))) continue;
        if (!QFileInfo::exists(candidate)) continue;
        return QFileInfo(candidate).absoluteFilePath();
    }
    return QString();
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    // 品牌名与配置目录统一为 Thesium，路径不再出现旧品牌 PaperStudio。
    QCoreApplication::setOrganizationName(QStringLiteral("Thesium"));
    QCoreApplication::setApplicationName(QStringLiteral("Thesium"));
    // 版本号来自 CMake 的 PROJECT_VERSION，避免 CMake、标题栏与安装包三处不一致。
    QCoreApplication::setApplicationVersion(QStringLiteral(THESIUM_VERSION));
    app.setApplicationDisplayName(QStringLiteral("Thesium"));
    // 必须在任何 QSettings 构造之前：把默认配置文件固定到 %APPDATA%\Thesium\Thesium.ini。
    paper::apppaths::applyDefaultSettingsPath();
    paper::apppaths::migrateLegacy();
    // v6.1.6：主题必须在主窗口构造前应用；提前读取持久化配置（默认浅色）。
    const int savedTheme = paper::AppConfig::load().themeMode;
    paper::theme::apply(&app,
                        static_cast<paper::theme::Mode>(qBound(0, savedTheme, 2)));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/paperstudio-64.png")));

    // 6.1.2（P1-7）：文档在构造期加载，show() 时窗口几何已确定，
    // 不会再出现「先出现 160×28 的窗口、12 秒后才恢复」的塌陷。
    MainWindow window(initialFileFromArguments());
    window.show();
    return app.exec();
}
