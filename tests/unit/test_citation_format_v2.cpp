#include <QtTest>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QSettings>
#include <QTemporaryDir>

#include "AppSettings.h"
#include "CitationFormatter.h"
#include "StyleManagerDialog.h"

using namespace PaperStudio::Bib;

class TestCitationFormatV2 : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void gbtOptions();
    void cseBranch();
    void bibliographyNumbering();
    void appConfigRoundTrip();
    void styleManagerDialog();
};

static QString tempSettingsDir;

void TestCitationFormatV2::initTestCase() {
    static QTemporaryDir dir;
    QVERIFY(dir.isValid());
    tempSettingsDir = dir.path();
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tempSettingsDir);
}

void TestCitationFormatV2::gbtOptions() {
    BibEntry e;
    e.type = QStringLiteral("online");
    e.fields.insert(QStringLiteral("author"),
                    QStringLiteral("Zhang, San and Li, Si and Wang, Wu and Zhao, Liu and Sun, Qi"));
    e.fields.insert(QStringLiteral("title"), QStringLiteral("Web Research"));
    e.fields.insert(QStringLiteral("year"), QStringLiteral("2024"));
    e.fields.insert(QStringLiteral("urldate"), QStringLiteral("2024-05-01"));

    FormatOptions options;
    options.gbtAuthorLimit = 2;
    options.gbtSpaceBeforeMarker = false;
    options.gbtEtAl = QStringLiteral("等");
    options.gbtWebAccessDate = true;
    const QString text = CitationFormatter::format(e, QStringLiteral("gbt7714"), 1, options);

    QVERIFY(text.contains(QStringLiteral("Zhang")));
    QVERIFY(text.contains(QStringLiteral("Li")));
    QVERIFY(!text.contains(QStringLiteral("Wang")));
    QVERIFY(text.contains(options.gbtEtAl));
    QVERIFY(!text.contains(QStringLiteral("et al")));
    const int marker = text.indexOf(QStringLiteral("[EB/OL]"));
    QVERIFY(marker > 0);
    QVERIFY(text.at(marker - 1) != QChar(' '));
    QVERIFY(text.contains(QStringLiteral("引用日期")));
    QVERIFY(text.contains(QStringLiteral("2024-05-01")));

    FormatOptions defaults;
    defaults.gbtWebAccessDate = false;
    const QString noAccess = CitationFormatter::format(e, QStringLiteral("gbt7714"), 1, defaults);
    QVERIFY(!noAccess.contains(QStringLiteral("引用日期")));

    BibEntry article = CitationFormatter::demoEntry();
    const QString spaced = CitationFormatter::format(article, QStringLiteral("gbt7714"), 1,
                                                     FormatOptions());
    QVERIFY(spaced.contains(QStringLiteral(" [J]")));
}

void TestCitationFormatV2::cseBranch() {
    BibEntry e;
    e.type = QStringLiteral("article");
    e.fields.insert(QStringLiteral("author"), QStringLiteral("Zhang, San"));
    e.fields.insert(QStringLiteral("title"), QStringLiteral("CSE Example"));
    e.fields.insert(QStringLiteral("journal"), QStringLiteral("Journal of Tests"));
    e.fields.insert(QStringLiteral("year"), QStringLiteral("2023"));
    const QString text = CitationFormatter::format(e, QStringLiteral("cse"), 4);
    QVERIFY(text.startsWith(QStringLiteral("[4]")));
    QVERIFY(text.contains(QStringLiteral("Zhang S")));
    QVERIFY(text.contains(QStringLiteral("CSE Example")));
}

void TestCitationFormatV2::bibliographyNumbering() {
    BibEntry first = CitationFormatter::demoEntry();
    BibEntry second = CitationFormatter::demoEntry();
    second.fields.insert(QStringLiteral("title"), QStringLiteral("Second Paper"));
    const QString text = CitationFormatter::formatBibliography(
        QList<BibEntry>{first, second}, QStringLiteral("gbt7714"));
    QCOMPARE(text.split(QLatin1Char('\n')).size(), 2);
    QVERIFY(text.contains(QStringLiteral("[1]")));
    QVERIFY(text.contains(QStringLiteral("[2]")));
    QVERIFY(text.contains(QStringLiteral("Second Paper")));
}

void TestCitationFormatV2::appConfigRoundTrip() {
    paper::AppConfig config = paper::AppConfig::defaults();
    config.gbtAuthorLimit = 5;
    config.gbtSpaceBeforeMarker = false;
    config.gbtEtAl = QStringLiteral("等Author");
    config.gbtWebAccessDate = false;
    config.stylesDir = QStringLiteral("C:/tmp/thesium-styles");
    config.save();

    const paper::AppConfig loaded = paper::AppConfig::load();
    QCOMPARE(loaded.gbtAuthorLimit, 5);
    QCOMPARE(loaded.gbtSpaceBeforeMarker, false);
    QCOMPARE(loaded.gbtEtAl, QStringLiteral("等Author"));
    QCOMPARE(loaded.gbtWebAccessDate, false);
    QCOMPARE(loaded.stylesDir, QStringLiteral("C:/tmp/thesium-styles"));
}

void TestCitationFormatV2::styleManagerDialog() {
    QTemporaryDir styles;
    QVERIFY(styles.isValid());

    paper::StyleManagerDialog dialog(nullptr, styles.path());
    QCOMPARE(dialog.objectName(), QStringLiteral("styleManagerDialog"));
    QListWidget* list = dialog.findChild<QListWidget*>(QStringLiteral("styleManagerList"));
    QVERIFY(list != nullptr);
    QVERIFY(list->count() > 0);
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("styleManagerImportCsl")) != nullptr);
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("styleManagerRegisterEns")) != nullptr);
    QVERIFY(dialog.findChild<QWidget*>(QStringLiteral("styleManagerOpenDir")) != nullptr);

    const QLabel* note = dialog.findChild<QLabel*>(QStringLiteral("styleManagerNote"));
    QVERIFY(note != nullptr);
    QVERIFY(note->text().contains(QStringLiteral(".ens")));
    QVERIFY(note->text().contains(QStringLiteral("不实现")));

    dialog.setStyleEnabled(QStringLiteral("apa"), false);
    QVERIFY(!dialog.enabledStyleIds().contains(QStringLiteral("apa")));

    const QString cslPath = styles.filePath(QStringLiteral("demo-csl.csl"));
    QFile csl(cslPath);
    QVERIFY(csl.open(QIODevice::WriteOnly));
    csl.write("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
              "<style xmlns=\"http://purl.org/net/xbiblio/csl\" id=\"demo-csl\" version=\"1.0\" class=\"in-text\">"
              "<info><title>Demo CSL</title></info></style>\n");
    csl.close();
    QString error;
    QVERIFY(dialog.importCslFile(cslPath, &error));
    QVERIFY(error.isEmpty());
    QVERIFY(dialog.enabledStyleIds().contains(QStringLiteral("demo-csl")));

    const QString ensPath = styles.filePath(QStringLiteral("custom.ens"));
    QFile ens(ensPath);
    QVERIFY(ens.open(QIODevice::WriteOnly));
    ens.write("testing ens registration only\n");
    ens.close();
    QVERIFY(dialog.registerEnsFile(ensPath, &error));
    QVERIFY(dialog.registeredEnsPaths().contains(QFileInfo(ensPath).absoluteFilePath()));
}

QTEST_MAIN(TestCitationFormatV2)
#include "test_citation_format_v2.moc"
