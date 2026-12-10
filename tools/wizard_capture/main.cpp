// 命令向导真实组件截图工具：离屏渲染四个页签与符号面板，输出 PNG。非产品依赖。
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPlainTextEdit>
#include <QPushButton>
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

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    theme::apply(&app);
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                 : QDir::currentPath();
    QDir().mkpath(out);

    CommandWizardDialog dlg;
    dlg.resize(1080, 760);
    auto* tabs = dlg.findChild<QTabWidget*>(QStringLiteral("wizardTabs"));

    // 注入真实数据快照，验证数据驱动预览（表格 / 引用）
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

    const char* names[] = {"table", "image", "formula", "cite"};
    for (int i = 0; i < 4; ++i) {
        tabs->setCurrentIndex(i);
        dlg.show();
        app.processEvents();
        save(&dlg, out + QStringLiteral("/wizard-%1-light.png").arg(QString::fromLatin1(names[i])));
    }

    SymbolPanel symbols;
    symbols.resize(560, 560);
    symbols.show();
    app.processEvents();
    save(&symbols, out + QStringLiteral("/wizard-symbols.png"));

    QFile log(out + QStringLiteral("/wizard_capture.log"));
    if (log.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream ts(&log);
        ts << "captured 4 wizard tabs + symbol panel\n";
    }
    return 0;
}
