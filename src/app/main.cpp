#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QStringList>
#include "AppPaths.h"
#include "MainWindow.h"
#include "ui/Theme.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    paper::theme::apply(&app);
    // 6.1.2：品牌名与配置目录统一为 Thesium，路径不再出现旧品牌 PaperStudio。
    QCoreApplication::setOrganizationName(QStringLiteral("Thesium"));
    QCoreApplication::setApplicationName(QStringLiteral("Thesium"));
    QCoreApplication::setApplicationVersion(QStringLiteral("6.1.2"));
    app.setApplicationDisplayName(QStringLiteral("Thesium"));
    // 必须在任何 QSettings 构造之前：把默认配置文件固定到 %APPDATA%\Thesium\Thesium.ini。
    paper::apppaths::applyDefaultSettingsPath();
    paper::apppaths::migrateLegacy();
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/paperstudio-64.png")));

    MainWindow window;
    window.show();
    // 命令行 / 文件关联打开：把第一个存在的文件参数交给主窗口。
    const QStringList args = QCoreApplication::arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString candidate = args.at(i);
        if (candidate.startsWith(QLatin1Char('-'))) continue;
        if (!QFileInfo::exists(candidate)) continue;
        window.openExternalFile(candidate);
        break;
    }
    return app.exec();
}
