#include <QtTest>

#include <QFile>
#include <QTextStream>

#include "AppSettings.h"
#include "PandocConverter.h"

using namespace paper;

class TestPandoc : public QObject {
    Q_OBJECT

private slots:
    void texToDocxArgs();
    void docxToTexArgs();
    void missingPandocFailsSafely();
    void configRoundtrip();
};

void TestPandoc::texToDocxArgs() {
    const QStringList args = PandocConverter::buildArgsTexToDocx(
        QStringLiteral("in.tex"), QStringLiteral("out.docx"), QStringLiteral("/res"));
    QVERIFY(args.contains(QStringLiteral("latex")));
    QVERIFY(args.contains(QStringLiteral("docx")));
    QVERIFY(args.contains(QStringLiteral("--standalone")));
    QVERIFY(args.contains(QStringLiteral("--resource-path")));
    QVERIFY(args.contains(QStringLiteral("/res")));
    QVERIFY(args.contains(QStringLiteral("in.tex")));
    QCOMPARE(args.at(args.indexOf(QStringLiteral("-o")) + 1), QStringLiteral("out.docx"));
}

void TestPandoc::docxToTexArgs() {
    const QStringList args = PandocConverter::buildArgsDocxToTex(
        QStringLiteral("in.docx"), QStringLiteral("out.tex"), QStringLiteral("/media"));
    QVERIFY(args.contains(QStringLiteral("docx")));
    QVERIFY(args.contains(QStringLiteral("latex")));
    QVERIFY(args.contains(QStringLiteral("--wrap=none")));
    QVERIFY(args.contains(QStringLiteral("--extract-media")));
    QVERIFY(args.contains(QStringLiteral("/media")));
    QVERIFY(args.contains(QStringLiteral("in.docx")));
}

void TestPandoc::missingPandocFailsSafely() {
    const PandocResult r = PandocConverter::run(QString(), QStringList{QStringLiteral("--version")});
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());
    QVERIFY(r.outputPath.isEmpty());
}

void TestPandoc::configRoundtrip() {
    AppConfig config = AppConfig::defaults();
    config.pandocPath = QStringLiteral("C:/tools/pandoc.exe");
    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       QStringLiteral("ThesiumTest"), QStringLiteral("pandoc"));
    config.saveTo(settings);
    const AppConfig loaded = AppConfig::loadFrom(settings);
    QCOMPARE(loaded.pandocPath, config.pandocPath);
}

QTEST_MAIN(TestPandoc)
#include "test_pandoc.moc"
