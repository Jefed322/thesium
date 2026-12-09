// 引擎自检回归（6.1.4）：把「引擎为什么编译不了」拆成可逐项解释的结论。
#include <QtTest>

#include <QDir>
#include <QTemporaryDir>

#include "EngineCheck.h"

using namespace paper;

class TestEngineCheck : public QObject {
    Q_OBJECT

private slots:
    void parsesVersion();
    void resolvesCacheDir();
    void formatsBytes();
    void healthyEngineHasNoIssues();
    void missingBinaryIsBlocking();
    void unwritableCacheSuggestsDefaultDir();
    void missingCacheSuggestsCreate();
    void offlineWithoutBundleIsBlocking();
    void firstRunSuggestsPredownload();
    void unreachableNetworkIsWarning();
    void lowDiskIsWarning();
    void gatherHandlesMissingEngine();
    void driveRootCacheFallsBackToDefault();
    void rootCacheIsWarningNotBundle();
    void xelatexHealthyReport();
    void xelatexMissingBinarySuggestsInstalledEngine();
    void xelatexMissingCtexIsBlocking();
    void xelatexMissingBibToolIsWarning();
};

void TestEngineCheck::parsesVersion() {
    QCOMPARE(parseTectonicVersion(QStringLiteral("Tectonic 0.15.0")),
             QStringLiteral("0.15.0"));
    QCOMPARE(parseTectonicVersion(QStringLiteral("tectonic 0.17.0\n")),
             QStringLiteral("0.17.0"));
    QCOMPARE(parseTectonicVersion(QStringLiteral("Tectonic 0.14.1-12-gabc")),
             QStringLiteral("0.14.1"));
    QVERIFY(parseTectonicVersion(QStringLiteral("panic: something")).isEmpty());
    QVERIFY(parseTectonicVersion(QString()).isEmpty());
}

void TestEngineCheck::resolvesCacheDir() {
    const QString fallback = effectiveBundleCacheDir(QString());
    QVERIFY(!fallback.isEmpty());
    QVERIFY(fallback.contains(QStringLiteral("Tectonic")));

    QCOMPARE(effectiveBundleCacheDir(QStringLiteral("D:/cache/tectonic/")),
             QStringLiteral("D:/cache/tectonic"));
    QCOMPARE(effectiveBundleCacheDir(QStringLiteral("  D:/cache/tectonic  ")),
             QStringLiteral("D:/cache/tectonic"));
}

void TestEngineCheck::formatsBytes() {
    QCOMPARE(humanBytes(512), QStringLiteral("512 B"));
    QCOMPARE(humanBytes(2048), QStringLiteral("2.0 KB"));
    QCOMPARE(humanBytes(5LL * 1024 * 1024), QStringLiteral("5.0 MB"));
    QCOMPARE(humanBytes(3LL * 1024 * 1024 * 1024), QStringLiteral("3.00 GB"));
    QCOMPARE(humanBytes(-1), QStringLiteral("未知"));
}

namespace {

EngineCheckFacts healthyFacts() {
    EngineCheckFacts facts;
    facts.binaryFound = true;
    facts.enginePath = QStringLiteral("C:/app/tools/tectonic/msvc/tectonic.exe");
    facts.version = QStringLiteral("0.15.0");
    facts.versionChecked = true;
    facts.cacheDir = QStringLiteral("C:/Users/u/AppData/Thesium/tectonic-cache");
    facts.cacheExists = true;
    facts.cacheWritable = true;
    facts.cacheBytes = 900LL * 1024 * 1024;
    facts.cacheHasBundle = true;
    facts.networkChecked = true;
    facts.networkReachable = true;
    facts.freeBytes = 50LL * 1024 * 1024 * 1024;
    return facts;
}

} // namespace

void TestEngineCheck::healthyEngineHasNoIssues() {
    const EngineCheckReport report = evaluateEngine(healthyFacts());
    QVERIFY(report.allOk());
    QVERIFY(!report.hasBlocking());
    QCOMPARE(report.countOf(EngineCheckItem::Fail), 0);
    QVERIFY(report.headline().contains(QStringLiteral("就绪")));
    QCOMPARE(report.items.size(), 6);
}

void TestEngineCheck::missingBinaryIsBlocking() {
    EngineCheckFacts facts = healthyFacts();
    facts.binaryFound = false;
    facts.enginePath.clear();
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
    QVERIFY(report.headline().contains(QStringLiteral("未就绪")));

    const EngineCheckItem* binary = nullptr;
    const EngineCheckItem* version = nullptr;
    for (const EngineCheckItem& item : report.items) {
        if (item.id == QStringLiteral("binary")) binary = &item;
        if (item.id == QStringLiteral("version")) version = &item;
    }
    QVERIFY(binary);
    QCOMPARE(binary->level, EngineCheckItem::Fail);
    QCOMPARE(binary->fix, QStringLiteral("open-settings"));
    QVERIFY(version);
    QCOMPARE(version->level, EngineCheckItem::Skip);
}

void TestEngineCheck::unwritableCacheSuggestsDefaultDir() {
    EngineCheckFacts facts = healthyFacts();
    facts.cacheWritable = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("cache")) continue;
        QCOMPARE(item.level, EngineCheckItem::Fail);
        QCOMPARE(item.fix, QStringLiteral("use-default-cache"));
        QVERIFY(item.detail.contains(QStringLiteral("不可写")));
        return;
    }
    QFAIL("缺少缓存目录检查项");
}

void TestEngineCheck::missingCacheSuggestsCreate() {
    EngineCheckFacts facts = healthyFacts();
    facts.cacheExists = false;
    facts.cacheWritable = false;
    facts.cacheBytes = 0;
    facts.cacheHasBundle = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(!report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("cache")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        QCOMPARE(item.fix, QStringLiteral("create-cache"));
        return;
    }
    QFAIL("缺少缓存目录检查项");
}

void TestEngineCheck::offlineWithoutBundleIsBlocking() {
    EngineCheckFacts facts = healthyFacts();
    facts.cacheHasBundle = false;
    facts.offline = true;
    facts.networkChecked = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
    bool found = false;
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("bundle")) continue;
        found = true;
        QCOMPARE(item.level, EngineCheckItem::Fail);
        QCOMPARE(item.fix, QStringLiteral("disable-offline"));
    }
    QVERIFY(found);
    // 离线时网络项应跳过而不是报错。
    for (const EngineCheckItem& item : report.items) {
        if (item.id == QStringLiteral("network")) {
            QCOMPARE(item.level, EngineCheckItem::Skip);
        }
    }
}

void TestEngineCheck::firstRunSuggestsPredownload() {
    EngineCheckFacts facts = healthyFacts();
    facts.cacheHasBundle = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(!report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("bundle")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        QCOMPARE(item.fix, QStringLiteral("predownload"));
        QVERIFY(item.detail.contains(QStringLiteral("2.8 GB")));
        return;
    }
    QFAIL("缺少宏包检查项");
}

void TestEngineCheck::unreachableNetworkIsWarning() {
    EngineCheckFacts facts = healthyFacts();
    facts.networkReachable = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(!report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("network")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        return;
    }
    QFAIL("缺少网络检查项");
}

void TestEngineCheck::lowDiskIsWarning() {
    EngineCheckFacts facts = healthyFacts();
    facts.freeBytes = 500LL * 1024 * 1024;   // 500 MB
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(!report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("disk")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        return;
    }
    QFAIL("缺少磁盘检查项");
}

void TestEngineCheck::gatherHandlesMissingEngine() {
    QTemporaryDir cache;
    QVERIFY(cache.isValid());

    EngineCheckInput input;
    input.tectonicPath = QStringLiteral("thesium-definitely-missing-engine");
    input.cacheDir = cache.path();
    input.checkVersion = true;
    input.checkNetwork = false;
    input.timeoutMs = 800;

    const EngineCheckFacts facts = gatherEngineFacts(input);
    QVERIFY(!facts.binaryFound);
    QVERIFY(facts.cacheExists);
    QVERIFY(facts.cacheWritable);
    QVERIFY(!facts.cacheHasBundle);
    QCOMPARE(facts.cacheDir, QDir::cleanPath(cache.path()));
    QVERIFY(facts.freeBytes > 0);

    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
}

void TestEngineCheck::driveRootCacheFallsBackToDefault() {
    // 实机截图里把缓存目录设成了 D://，结果被判成「已有 52 GB 宏包缓存」。
    QVERIFY(bundleCacheConfiguredAsRoot(QStringLiteral("D:/")));
    QVERIFY(bundleCacheConfiguredAsRoot(QStringLiteral("C:////")));
    QVERIFY(!bundleCacheConfiguredAsRoot(QStringLiteral("D:/cache")));
    QVERIFY(!bundleCacheConfiguredAsRoot(QString()));

    const QString fallback = effectiveBundleCacheDir(QString());
    QCOMPARE(effectiveBundleCacheDir(QStringLiteral("D:/")), fallback);
    QCOMPARE(effectiveBundleCacheDir(QStringLiteral("D:/cache/tectonic/")),
             QStringLiteral("D:/cache/tectonic"));
}

void TestEngineCheck::rootCacheIsWarningNotBundle() {
    EngineCheckFacts facts = healthyFacts();
    facts.cacheConfiguredAsRoot = true;
    facts.cacheHasBundle = false;
    const EngineCheckReport report = evaluateEngine(facts);
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("cache")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        QCOMPARE(item.fix, QStringLiteral("use-default-cache"));
        QVERIFY(item.detail.contains(QStringLiteral("磁盘根目录")));
        return;
    }
    QFAIL("缺少缓存目录检查项");
}

namespace {

EngineCheckFacts healthyXelatexFacts() {
    EngineCheckFacts facts;
    facts.profile = QStringLiteral("xelatex");
    facts.engineName = QStringLiteral("xelatex");
    facts.enginePath = QStringLiteral("C:/texlive/2024/bin/windows/xelatex.exe");
    facts.binaryFound = true;
    facts.version = QStringLiteral("3.141592653-2.6-0.999996");
    facts.distribution = QStringLiteral("TeX Live 2024");
    facts.versionChecked = true;
    facts.outputDir = QStringLiteral("C:/work/.paperstudio-build");
    facts.outputDirChecked = true;
    facts.outputDirWritable = true;
    facts.packageDbChecked = true;
    facts.packageDbOk = true;
    facts.freeBytes = 50LL * 1024 * 1024 * 1024;
    return facts;
}

} // namespace

void TestEngineCheck::xelatexHealthyReport() {
    const EngineCheckReport report = evaluateEngine(healthyXelatexFacts());
    QVERIFY(!report.hasBlocking());
    QVERIFY(report.allOk());
    QCOMPARE(report.items.size(), 5);   // 引擎 / 版本 / 宏包库 / 输出目录 / 磁盘

    bool sawTectonicOnly = false;
    for (const EngineCheckItem& item : report.items) {
        if (item.id == QStringLiteral("cache") || item.id == QStringLiteral("bundle")
            || item.id == QStringLiteral("network")) {
            sawTectonicOnly = true;
        }
    }
    QVERIFY2(!sawTectonicOnly, "XeLaTeX 档案不应出现宏包缓存/镜像检查项");
}

void TestEngineCheck::xelatexMissingBinarySuggestsInstalledEngine() {
    EngineCheckFacts facts = healthyXelatexFacts();
    facts.binaryFound = false;
    facts.enginePath.clear();
    facts.version.clear();
    facts.versionChecked = false;
    facts.packageDbChecked = false;
    facts.packageDbOk = false;
    facts.hasAlternative = true;
    facts.alternativeProfile = QStringLiteral("xelatex");
    facts.alternativePath = QStringLiteral("C:/texlive/2024/bin/windows/xelatex.exe");
    facts.alternativeName = QStringLiteral("TeX Live 2024（XeLaTeX）");

    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
    bool found = false;
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("binary")) continue;
        found = true;
        QCOMPARE(item.fix, QStringLiteral("use-detected-engine"));
        QVERIFY(item.advice.contains(QStringLiteral("TeX Live 2024")));
    }
    QVERIFY(found);
}

void TestEngineCheck::xelatexMissingCtexIsBlocking() {
    EngineCheckFacts facts = healthyXelatexFacts();
    facts.packageDbOk = false;
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("packages")) continue;
        QCOMPARE(item.level, EngineCheckItem::Fail);
        QVERIFY(item.detail.contains(QStringLiteral("ctexart.cls")));
        QVERIFY(item.advice.contains(QStringLiteral("collection-langchinese")));
        return;
    }
    QFAIL("缺少宏包库检查项");
}

void TestEngineCheck::xelatexMissingBibToolIsWarning() {
    EngineCheckFacts facts = healthyXelatexFacts();
    facts.bibToolRequired = QStringLiteral("biber");
    facts.bibToolChecked = true;
    facts.bibToolFound = false;
    facts.bibToolName = QStringLiteral("biber");
    const EngineCheckReport report = evaluateEngine(facts);
    QVERIFY(!report.hasBlocking());
    for (const EngineCheckItem& item : report.items) {
        if (item.id != QStringLiteral("bib")) continue;
        QCOMPARE(item.level, EngineCheckItem::Warn);
        QVERIFY(item.detail.contains(QStringLiteral("biber")));
        return;
    }
    QFAIL("缺少参考文献工具检查项");
}

QTEST_MAIN(TestEngineCheck)
#include "test_engine_check.moc"
