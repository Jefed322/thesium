#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include "MainWindow.h"
#include "ui/Theme.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    paper::theme::apply(&app);
    QCoreApplication::setOrganizationName(QStringLiteral("PaperStudio"));
    QCoreApplication::setApplicationName(QStringLiteral("PaperStudio"));
    QCoreApplication::setApplicationVersion(QStringLiteral("6.0.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/paperstudio-64.png")));

    MainWindow window;
    window.show();
    return app.exec();
}
