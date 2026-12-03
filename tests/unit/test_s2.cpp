#include <QtTest>
#include "SyncTexParser.h"
#include "CompileService.h"
#include <QFileInfo>
#include <QTemporaryDir>
#include <QFile>
#include <QTextStream>

using namespace paper;

class S2Test : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void testSyncTexParseText();
    void testSyncTexForwardBackward();
    void testSyncTexFromFile();
    void testLogParsing();
};

void S2Test::testSyncTexParseText() {
    // 模拟 Tectonic 输出：[page,row:line,column(scaled)
    const QString syn = QStringLiteral(
        "SyncTeX Version:1\n"
        "Input:1:test.tex\n"
        "Output:pdf\n"
        "Content:\n"
        "{1\n"
        "[1,12:7292191,35529184:0,0,0\n"
        "[1,16:7292191,45134000:0,0,0\n"
        "}\n");
    SyncTexParser parser;
    parser.parseText(syn);
    QVERIFY(parser.pointCount() >= 2);

    const SyncPoint* p12 = parser.forward(12);
    QVERIFY(p12 != nullptr);
    QCOMPARE(p12->page, 1);
    QCOMPARE(p12->line, 12);
    // 35529184 / 65536 ≈ 542.1
    QVERIFY(p12->x > 500.0 && p12->x < 600.0);
}

void S2Test::testSyncTexForwardBackward() {
    SyncTexParser parser;
    parser.parseText(QStringLiteral(
        "[1,10:1000000,1000000:0,0,0\n"
        "[1,20:2000000,2000000:0,0,0\n"
        "[1,30:3000000,3000000:0,0,0\n"));
    // scaled → pt: 1000000/65536 ≈ 15.26
    const SyncPoint* fwd = parser.forward(20);
    QVERIFY(fwd != nullptr);
    QCOMPARE(fwd->line, 20);
    const SyncPoint* bwd = parser.backward(1, fwd->x, fwd->y);
    QVERIFY(bwd != nullptr);
    QCOMPARE(bwd->line, 20);
}

void S2Test::testSyncTexFromFile() {
    // 用临时纯文本文件验证 parseFile（.gz 解压由 Python 原型覆盖）
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("test.synctex"));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QTextStream out(&f);
    out << QStringLiteral("SyncTeX Version:1\nContent:\n[1,25:1000000,2000000:0,0,0\n");
    f.close();
    SyncTexParser parser;
    QVERIFY(parser.parseFile(path));
    const SyncPoint* p = parser.forward(25);
    QVERIFY(p != nullptr);
    QCOMPARE(p->line, 25);
}

void S2Test::testLogParsing() {
    const QString log = QStringLiteral(
        "./main.tex:15: Undefined control sequence.\n"
        "LaTeX Warning: Reference `fig:1' undefined.\n"
        "! Package inputenc Error: Unicode char\n");
    const auto errors = CompileService::parseLog(log);
    QVERIFY(errors.size() >= 2);
    bool foundLine15 = false;
    for (const auto& e : errors) {
        if (e.line == 15 && e.kind == QStringLiteral("error")) foundLine15 = true;
    }
    QVERIFY(foundLine15);
}

QTEST_MAIN(S2Test)
#include "test_s2.moc"
