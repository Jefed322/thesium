#include <QtTest>
#include <QComboBox>
#include <QDateTime>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTabWidget>

#include "AppSettings.h"
#include "EngineProfile.h"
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
    void encodingWrite();
    void bufferRestore();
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
    QVERIFY(gb != utf8);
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

QTEST_MAIN(TestSettingsEngine)
#include "test_settings_engine.moc"
