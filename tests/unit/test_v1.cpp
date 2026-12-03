#include <QtTest>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>

#include "AppSettings.h"
#include "CitationCard.h"
#include "CitationFixDialog.h"
#include "LocalLibrary.h"

using namespace PaperStudio::Bib;

class TestV1 : public QObject {
    Q_OBJECT

private slots:
    void citationCardShowsMetadataAndMissingKey();
    void citationFixesReplaceAndRemoveKeys();
    void appSettingsPersist();
};

void TestV1::citationCardShowsMetadataAndMissingKey() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    LocalLibrary library(QDir(dir.path()).absoluteFilePath(QStringLiteral("library.bib")));

    BibEntry entry;
    entry.type = QStringLiteral("article");
    entry.key = QStringLiteral("k2024");
    entry.fields.insert(QStringLiteral("title"), QStringLiteral("中文题名测试"));
    entry.fields.insert(QStringLiteral("author"), QStringLiteral("张三"));
    entry.fields.insert(QStringLiteral("year"), QStringLiteral("2024"));
    entry.fields.insert(QStringLiteral("journal"), QStringLiteral("测试期刊"));
    library.add(entry, false);

    const QString html = paper::citationCardHtml(
        {QStringLiteral("k2024"), QStringLiteral("missing2025")}, library);
    QVERIFY(html.contains(QStringLiteral("中文题名测试")));
    QVERIFY(html.contains(QStringLiteral("张三")));
    QVERIFY(html.contains(QStringLiteral("2024")));
    QVERIFY(html.contains(QStringLiteral("missing2025")));
    QVERIFY(html.contains(QStringLiteral("未在本地库找到")));
}

void TestV1::citationFixesReplaceAndRemoveKeys() {
    const QString source = QStringLiteral("A \\cite{old,keep} B \\citep{old} C");
    QList<paper::CitationFixDialog::Fix> fixes;
    fixes << paper::CitationFixDialog::Fix{QStringLiteral("old"), QStringLiteral("new"), false};
    fixes << paper::CitationFixDialog::Fix{QStringLiteral("keep"), QString(), true};

    const QString fixed = paper::applyCitationFixes(source, fixes);
    QCOMPARE(fixed, QStringLiteral("A \\cite{new} B \\citep{new} C"));

    QList<paper::CitationFixDialog::Fix> removals;
    removals << paper::CitationFixDialog::Fix{QStringLiteral("new"), QString(), true};
    QCOMPARE(paper::applyCitationFixes(fixed, removals),
             QStringLiteral("A  B  C"));
}

void TestV1::appSettingsPersist() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ini = QDir(dir.path()).absoluteFilePath(QStringLiteral("settings.ini"));
    QSettings settings(ini, QSettings::IniFormat);

    paper::AppConfig config = paper::AppConfig::defaults();
    config.tectonicPath = QStringLiteral("/fake/tectonic.exe");
    config.enabledSources = {QStringLiteral("crossref")};
    config.cacheTtlHours = 6;
    config.compileTimeoutSec = 120;
    config.saveTo(settings);

    const paper::AppConfig loaded = paper::AppConfig::loadFrom(settings);
    QCOMPARE(loaded.tectonicPath, config.tectonicPath);
    QCOMPARE(loaded.enabledSources, config.enabledSources);
    QCOMPARE(loaded.cacheTtlHours, 6);
    QCOMPARE(loaded.compileTimeoutSec, 120);

    // 用户显式关闭全部在线源时，空列表也应持久化（不被默认值覆盖）。
    config.enabledSources.clear();
    config.saveTo(settings);
    QVERIFY(paper::AppConfig::loadFrom(settings).enabledSources.isEmpty());
}

QTEST_MAIN(TestV1)
#include "test_v1.moc"
