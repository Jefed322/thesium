#include <QtTest/QtTest>

#include "CompileCache.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace paper;

class TestCompileCache : public QObject {
    Q_OBJECT

private slots:
    void keyChangesWithInputs();
    void storeAndRestore();
    void differentKeyMisses();
};

void TestCompileCache::keyChangesWithInputs() {
    const QString a = CompileCache::key(QStringLiteral("src"), QStringLiteral("bib"),
                                        QStringLiteral("preamble"), QStringLiteral("v1"));
    const QString b = CompileCache::key(QStringLiteral("src2"), QStringLiteral("bib"),
                                        QStringLiteral("preamble"), QStringLiteral("v1"));
    const QString c = CompileCache::key(QStringLiteral("src"), QStringLiteral("bib"),
                                        QStringLiteral("preamble"), QStringLiteral("v2"));
    QVERIFY(a != b);
    QVERIFY(a != c);
    QCOMPARE(a.size(), 64);
}

void TestCompileCache::storeAndRestore() {
    QTemporaryDir root;
    QTemporaryDir target;
    QVERIFY(root.isValid() && target.isValid());
    QDir().mkpath(root.path());
    QFile pdf(QDir(root.path()).absoluteFilePath(QStringLiteral("main.pdf")));
    QVERIFY(pdf.open(QIODevice::WriteOnly));
    QVERIFY(pdf.write("%PDF-1.4 test\n") > 0);
    pdf.close();

    CompileCache cache(root.path());
    const QString key = CompileCache::key(QStringLiteral("s"), QStringLiteral("b"),
                                          QStringLiteral("p"), QStringLiteral("e"));
    QVERIFY(cache.store(key, root.path()));
    QVERIFY(cache.restore(key, target.path()));
    QVERIFY(QFile::exists(QDir(target.path()).absoluteFilePath(QStringLiteral("main.pdf"))));
}

void TestCompileCache::differentKeyMisses() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    CompileCache cache(root.path());
    QVERIFY(!cache.restore(QStringLiteral("deadbeef"), root.path()));
}

QTEST_MAIN(TestCompileCache)
#include "test_compile_cache.moc"
