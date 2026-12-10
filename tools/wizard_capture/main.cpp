// 命令向导真实组件截图工具：离屏渲染四个页签与符号面板，输出亮/暗双主题 PNG。非产品依赖。
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTextStream>

#include "CommandWizardDialog.h"
#include "SymbolPanel.h"
#include "Theme.h"

using namespace paper;

static void save(QWidget* w, const QString& path) {
    QPixmap pm = w->grab();
    pm.save(path, "PNG");
}

static void seedData(CommandWizardDialog& dlg, QApplication& app) {
    auto* paste = dlg.findChild<QPlainTextEdit*>(QStringLiteral("wizardPaste"));
    if (paste) {
        paste->setPlainText(QStringLiteral(
            "维度\t分类\tMargalef\tShannon\tSimpson\tPielou\tBerger-Parker\n"
            "浮游植物\t样点1\t2.31\t1.87\t0.72\t0.53\t0.18\n"
            "浮游植物\t样点2\t2.05\t1.64\t0.68\t0.49\t0.22\n"
            "浮游动物\t样点1\t1.92\t1.45\t0.61\t0.44\t0.27"));
    }
    QVector<WizardCiteItem> cites;
    cites.append({QStringLiteral("zhang2023"), QStringLiteral("混合方法研究设计"), QStringLiteral("2023")});
    cites.append({QStringLiteral("li2024"), QStringLiteral("本土语境的观察数据"), QStringLiteral("2024")});
    dlg.setCiteEntries(cites);
    auto* citeList = dlg.findChild<QListWidget*>(QStringLiteral("wizardCiteList"));
    if (citeList && citeList->count() >= 2) {
        citeList->item(0)->setCheckState(Qt::Checked);
        citeList->item(1)->setCheckState(Qt::Checked);
    }
    app.processEvents();
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                 : QDir::currentPath();
    QDir().mkpath(out);

    struct ThemeCase { theme::Mode mode; const char* tag; };
    const ThemeCase cases[] = {
        {theme::Mode::Light, "light"},
        {theme::Mode::Dark,  "dark"},
    };
    const char* names[] = {"table", "image", "formula", "cite"};

    for (const auto& tc : cases) {
        theme::apply(&app, tc.mode);
        CommandWizardDialog dlg;
        dlg.resize(1080, 760);
        auto* tabs = dlg.findChild<QTabWidget*>(QStringLiteral("wizardTabs"));
        seedData(dlg, app);
        for (int i = 0; i < 4; ++i) {
            tabs->setCurrentIndex(i);
            dlg.show();
            app.processEvents();
            save(&dlg, out + QStringLiteral("/wizard-%1-%2.png")
                            .arg(QString::fromLatin1(names[i]), QString::fromLatin1(tc.tag)));
        }
        SymbolPanel symbols;
        symbols.resize(560, 560);
        symbols.show();
        app.processEvents();
        save(&symbols, out + QStringLiteral("/wizard-symbols-%1.png").arg(QString::fromLatin1(tc.tag)));
    }

    QFile log(out + QStringLiteral("/wizard_capture.log"));
    if (log.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&log);
        ts << "captured 4 wizard tabs + symbol panel x 2 themes\n";
    }
    return 0;
}
