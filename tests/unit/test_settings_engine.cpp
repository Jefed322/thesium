#include <QtTest>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTabWidget>

#include "AppSettings.h"
#include "EngineProfile.h"
#include "CompileService.h"
#include "SessionStore.h"
#include "SettingsDialog.h"

using namespace paper;

class TestSettingsEngine : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void configRoundTrip();
    void settingsDialogTabs();
    void engineArgs();
    void bundleConfigRoundTrip();
    void compileProgressClassification();
    void settingsDialogHasBundleFields();
    void encodingWrite();
    void bufferRestore();
    void xelatexArgsAreFileLineError();
    void detectsBibliographyTool();
    void parsesDistributionAndVersion();
    void multipassSignals();
    void parsesBangErrorFormat();
    void engineCandidatesAreAbsolute();
    void detectsLocalEngineIfInstalled();
};

void TestSettingsEngine::initTestCase() {
    static QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
}

void TestSettingsEngine::configRoundTrip() {
    AppConfig config = AppConfig::defaults();
    config.engineProfile = QStringLiteral("xelatex");
    config.enginePath = QStringLiteral("C:/tex/xelatex.exe");
    config.encoding = QStringLiteral("GB18030");
    config.editorFont = QStringLiteral("Consolas");
    config.colorScheme = QStringLiteral("soft");
    config.spellLanguage = QStringLiteral("en_US");
    config.autoRestoreBuffer = false;
    config.enableCompletion = false;
    config.enableFolding = false;
    config.enableLint = false;
    config.showSymbolPanel = true;
    config.save();

    const AppConfig loaded = AppConfig::load();
    QCOMPARE(loaded.engineProfile, QStringLiteral("xelatex"));
    QCOMPARE(loaded.enginePath, QStringLiteral("C:/tex/xelatex.exe"));
    QCOMPARE(loaded.encoding, QStringLiteral("GB18030"));
    QCOMPARE(loaded.editorFont, QStringLiteral("Consolas"));
    QCOMPARE(loaded.colorScheme, QStringLiteral("soft"));
    QCOMPARE(loaded.spellLanguage, QStringLiteral("en_US"));
    QCOMPARE(loaded.autoRestoreBuffer, false);
    QCOMPARE(loaded.enableCompletion, false);
    QCOMPARE(loaded.enableFolding, false);
    QCOMPARE(loaded.enableLint, false);
    QCOMPARE(loaded.showSymbolPanel, true);
}

void TestSettingsEngine::settingsDialogTabs() {
    AppConfig config = AppConfig::defaults();
    SettingsDialog dialog(config);
    QTabWidget* tabs = dialog.findChild<QTabWidget*>();
    QVERIFY(tabs != nullptr);
    QVERIFY(tabs->count() >= 7);
    QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("settingsOpenKeymap")) != nullptr);

    auto* profile = dialog.findChild<QComboBox*>(QStringLiteral("settingsEngineProfile"));
    QVERIFY(profile != nullptr);
    profile->setCurrentIndex(profile->findData(QStringLiteral("xelatex")));
    auto* path = dialog.findChild<QLineEdit*>(QStringLiteral("settingsEnginePath"));
    QVERIFY(path != nullptr);
    path->setText(QStringLiteral("xelatex"));
    QCOMPARE(dialog.config().engineProfile, QStringLiteral("xelatex"));
    QCOMPARE(dialog.config().enginePath, QStringLiteral("xelatex"));
}

void TestSettingsEngine::engineArgs() {
    const QStringList tectonic = EngineProfileResolver::buildArgs(
        QStringLiteral("tectonic"), QStringLiteral("main.tex"), QStringLiteral("out"), true);
    QVERIFY(tectonic.contains(QStringLiteral("-X")));
    QVERIFY(tectonic.contains(QStringLiteral("compile")));
    QVERIFY(tectonic.contains(QStringLiteral("--outdir")));

    const QStringList xelatex = EngineProfileResolver::buildArgs(
        QStringLiteral("xelatex"), QStringLiteral("main.tex"), QStringLiteral("out"), true);
    QVERIFY(xelatex.contains(QStringLiteral("-synctex=1")));
    QVERIFY(xelatex.contains(QStringLiteral("-output-directory")));
    QVERIFY(xelatex.contains(QStringLiteral("main.tex")));
    QCOMPARE(EngineProfileResolver::resolve(QStringLiteral("unknown")).id,
             QStringLiteral("tectonic"));
}

void TestSettingsEngine::encodingWrite() {
    const QString source = QStringLiteral("中文公式 α");
    const QByteArray utf8 = EngineProfileResolver::encodeSource(source, QStringLiteral("UTF-8"));
    const QByteArray gb = EngineProfileResolver::encodeSource(source, QStringLiteral("GB18030"));
    QCOMPARE(utf8, source.toUtf8());
#ifdef Q_OS_WIN
    QVERIFY(gb != utf8);
#else
    // GB18030 编码走 Windows API；其他平台按实现回退 UTF-8。
    QCOMPARE(gb, utf8);
#endif
    QVERIFY(!gb.isEmpty());
}

void TestSettingsEngine::bufferRestore() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    DocumentSnapshot snapshot;
    snapshot.filePath = dir.filePath(QStringLiteral("paper.tex"));
    snapshot.source = QStringLiteral("\\begin{document}\n未保存正文\n\\end{document}\n");
    snapshot.cursorPos = 12;
    snapshot.mode = QStringLiteral("source");
    snapshot.timestampMs = QDateTime::currentMSecsSinceEpoch() + 5000;
    snapshot.dirty = true;
    QVERIFY(store.saveSnapshot(snapshot));

    const DocumentSnapshot restored = store.loadSnapshot(snapshot.filePath);
    QCOMPARE(restored.source, snapshot.source);
    QCOMPARE(restored.cursorPos, 12);
    QCOMPARE(restored.mode, QStringLiteral("source"));
    QVERIFY(store.snapshotIsNewerThanFile(restored));
}

void TestSettingsEngine::bundleConfigRoundTrip() {
    AppConfig config = AppConfig::defaults();
    config.bundleCacheDir = QStringLiteral("D:/cache/tectonic");
    config.bundleMirrorUrl = QStringLiteral("https://mirror.example/default_bundle.tar");
    config.bundleOffline = true;
    QSettings settings;
    config.saveTo(settings);
    settings.sync(); // QSettings 不保证立刻落盘，另一个实例读取前先同步。

    // AppConfig::load() 固定读 %APPDATA%\Thesium，这里改用同一 ini 文件的独立实例。
    QSettings reread(settings.fileName(), QSettings::IniFormat);
    const AppConfig loaded = AppConfig::loadFrom(reread);
    QCOMPARE(loaded.bundleCacheDir, config.bundleCacheDir);
    QCOMPARE(loaded.bundleMirrorUrl, config.bundleMirrorUrl);
    QVERIFY(loaded.bundleOffline);
}

void TestSettingsEngine::compileProgressClassification() {
    // P2-12：首次编译下载数 GB 宏包时，界面必须能说出「正在下载 / 生成格式 / 编译 / 出 PDF」。
    CompileProgress p{QStringLiteral("准备工程"), 3, QString()};
    p = CompileService::classifyLine(QStringLiteral("note: downloading index"), p);
    QCOMPARE(p.stage, QStringLiteral("下载宏包"));
    QVERIFY(p.percent >= 0 && p.percent < 60);

    p = CompileService::classifyLine(QStringLiteral("note: generating format file"), p);
    QCOMPARE(p.stage, QStringLiteral("生成格式"));

    p = CompileService::classifyLine(QStringLiteral("note: Running TeX ..."), p);
    QCOMPARE(p.stage, QStringLiteral("编译"));

    p = CompileService::classifyLine(QStringLiteral("note: writing PDF"), p);
    QCOMPARE(p.stage, QStringLiteral("出 PDF"));

    // 无关日志不改变阶段，只更新 detail。
    const QString stage = p.stage;
    p = CompileService::classifyLine(QStringLiteral("random noise"), p);
    QCOMPARE(p.stage, stage);

    // 带百分比的下载行要被夹取到合理区间。
    CompileProgress q{QStringLiteral("下载宏包"), 15, QString()};
    q = CompileService::classifyLine(QStringLiteral("downloading 100%"), q);
    QVERIFY(q.percent >= 5 && q.percent <= 55);
}

void TestSettingsEngine::settingsDialogHasBundleFields() {
    AppConfig config = AppConfig::defaults();
    SettingsDialog dialog(config);
    QVERIFY(dialog.findChild<QLineEdit*>(QStringLiteral("settingsBundleCacheDir")));
    QVERIFY(dialog.findChild<QLineEdit*>(QStringLiteral("settingsBundleMirror")));
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("settingsBundleOffline")));
    QVERIFY(dialog.findChild<QLineEdit*>(QStringLiteral("settingsConfigDir")));
    QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("settingsOpenConfigDir")));
    QVERIFY(dialog.findChild<QPushButton*>(QStringLiteral("settingsClearBundleCache")));
}

void TestSettingsEngine::xelatexArgsAreFileLineError() {
    // -file-line-error 让 XeTeX 的错误统一成 file:line: 格式，parseLog 才定位得到。
    const QStringList args = EngineProfileResolver::buildArgs(
        QStringLiteral("xelatex"), QStringLiteral("main.tex"), QStringLiteral("out"), true);
    QVERIFY(args.contains(QStringLiteral("-file-line-error")));
    QVERIFY(args.contains(QStringLiteral("-interaction=nonstopmode")));
}

void TestSettingsEngine::detectsBibliographyTool() {
    QCOMPARE(EngineProfileResolver::bibliographyTool(
                 QStringLiteral("\\usepackage[backend=biber]{biblatex}")),
             QStringLiteral("biber"));
    QCOMPARE(EngineProfileResolver::bibliographyTool(
                 QStringLiteral("\\bibliography{references}")),
             QStringLiteral("bibtex"));
    QCOMPARE(EngineProfileResolver::bibliographyTool(
                 QStringLiteral("见 \\cite{zhang2023}")),
             QStringLiteral("bibtex"));
    QVERIFY(EngineProfileResolver::bibliographyTool(
                QStringLiteral("\\section{绪论} 没有引用")).isEmpty());
}

void TestSettingsEngine::parsesDistributionAndVersion() {
    const QString texlive = QStringLiteral(
        "XeTeX 3.141592653-2.6-0.999996 (TeX Live 2024)\n"
        "kpathsea version 6.4.0");
    QCOMPARE(EngineProfileResolver::parseDistribution(texlive), QStringLiteral("TeX Live 2024"));
    QCOMPARE(EngineProfileResolver::parseVersion(texlive),
             QStringLiteral("3.141592653-2.6-0.999996"));

    const QString miktex = QStringLiteral("MiKTeX-XeTeX 4.11 (MiKTeX 24.1)");
    QCOMPARE(EngineProfileResolver::parseDistribution(miktex), QStringLiteral("MiKTeX 24.1"));
    QCOMPARE(EngineProfileResolver::parseVersion(miktex), QStringLiteral("4.11"));

    QCOMPARE(EngineProfileResolver::parseDistribution(QStringLiteral("Tectonic 0.15.0")),
             QStringLiteral("Tectonic"));
    QVERIFY(EngineProfileResolver::parseDistribution(QStringLiteral("garbage")).isEmpty());
}

void TestSettingsEngine::multipassSignals() {
    QVERIFY(CompileService::logNeedsAnotherPass(
        QStringLiteral("LaTeX Warning: Label(s) may have changed. Rerun to get cross-references right.")));
    QVERIFY(CompileService::logNeedsAnotherPass(
        QStringLiteral("Package biblatex Warning: Please (re)run Biber on the file")));
    QVERIFY(CompileService::logNeedsAnotherPass(
        QStringLiteral("LaTeX Warning: There were undefined references.")));
    QVERIFY(!CompileService::logNeedsAnotherPass(
        QStringLiteral("Output written on main.pdf (3 pages).")));
}

void TestSettingsEngine::parsesBangErrorFormat() {
    // 未加 -file-line-error 时 XeTeX 用两行格式；老日志、第三方引擎也会这样输出。
    const QString log = QStringLiteral(
        "This is XeTeX, Version 3.141592653\n"
        "! Undefined control sequence.\n"
        "l.12 \\foo\n"
        "! LaTeX Error: File `ctexart.cls' not found.\n");
    const QVector<CompileError> errors = CompileService::parseLog(log);
    QVERIFY(errors.size() >= 2);
    QCOMPARE(errors.at(0).kind, QStringLiteral("error"));
    QVERIFY(errors.at(0).message.contains(QStringLiteral("Undefined control sequence")));
    QCOMPARE(errors.at(0).line, 12);
    QVERIFY(errors.at(1).message.contains(QStringLiteral("ctexart.cls")));
}

void TestSettingsEngine::engineCandidatesAreAbsolute() {
    // 候选清单用于「检测本机」，不应给出相对路径让人踩坑。
    const QStringList xelatex = EngineProfileResolver::xelatexCandidates();
    QVERIFY(!xelatex.isEmpty());
    for (const QString& path : xelatex) {
        QVERIFY2(QDir::isAbsolutePath(path), qPrintable(path));
    }
    const QStringList tectonic = EngineProfileResolver::tectonicCandidates();
    for (const QString& path : tectonic) {
        QVERIFY2(QDir::isAbsolutePath(path), qPrintable(path));
    }
}

void TestSettingsEngine::detectsLocalEngineIfInstalled() {
    // 真机验证：本机装了 TeX Live / MiKTeX 时，探测必须能直接给出可执行文件路径。
    const QList<paper::InstalledEngine> engines =
        EngineProfileResolver::detectInstalledEngines(4000);
    if (engines.isEmpty()) QSKIP("本机未安装 TeX 发行版");
    bool foundXelatex = false;
    for (const paper::InstalledEngine& engine : engines) {
        QVERIFY(QFileInfo(engine.path).isAbsolute());
        QVERIFY2(QFileInfo::exists(engine.path), qPrintable(engine.path));
        if (engine.profileId != QStringLiteral("xelatex")) continue;
        foundXelatex = true;
        QVERIFY2(!engine.distribution.isEmpty(), qPrintable(engine.path));
        QVERIFY2(!engine.displayName().isEmpty(), qPrintable(engine.path));
    }
    // CI 上只有随包携带的 Tectonic 时，不应把「未装 XeLaTeX」误判成缺陷。
    if (!foundXelatex) QSKIP("本机未安装 XeLaTeX（仅有 Tectonic）");
}

QTEST_MAIN(TestSettingsEngine)
#include "test_settings_engine.moc"
