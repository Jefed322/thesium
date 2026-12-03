#include <QtTest>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "RevisionLayer.h"

using namespace paper;

class TestRevisionsV6 : public QObject {
    Q_OBJECT

private slots:
    void jsonRoundtrip();
    void acceptRejectStates();
    void rejectAllDoesNotPolluteSource();
};

void TestRevisionsV6::jsonRoundtrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    RevisionLayer layer(dir.path());
    SourceRange range;
    range.start = 3;
    range.end = 7;
    const Revision rev = layer.addRevision(QStringLiteral("anchor-1"),
                                           QStringLiteral("alice"), range,
                                           QStringLiteral("new text"),
                                           QStringLiteral("old text"),
                                           QStringLiteral("hash-1"));
    const Comment cmt = layer.addComment(QStringLiteral("anchor-1"),
                                         QStringLiteral("old text"),
                                         QStringLiteral("bob"),
                                         QStringLiteral("please verify"));

    QVERIFY(layer.save());
    QVERIFY(QFile::exists(layer.revisionsPath()));
    QVERIFY(QFile::exists(layer.commentsPath()));

    RevisionLayer loaded(dir.path());
    QVERIFY(loaded.load());
    QCOMPARE(loaded.revisions().size(), 1);
    QCOMPARE(loaded.comments().size(), 1);
    QCOMPARE(loaded.revisions().first().id, rev.id);
    QCOMPARE(loaded.revisions().first().oldRange.start, 3);
    QCOMPARE(loaded.revisions().first().oldRange.end, 7);
    QCOMPARE(loaded.revisions().first().inserted, QStringLiteral("new text"));
    QCOMPARE(loaded.revisions().first().contextHash, QStringLiteral("hash-1"));
    QCOMPARE(loaded.comments().first().id, cmt.id);
    QCOMPARE(loaded.comments().first().text, QStringLiteral("please verify"));
    QCOMPARE(loaded.byAnchor(QStringLiteral("anchor-1")).size(), 1);
    QCOMPARE(loaded.commentsByAnchor(QStringLiteral("anchor-1")).size(), 1);
}

void TestRevisionsV6::acceptRejectStates() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    RevisionLayer layer(dir.path());
    SourceRange range;
    range.start = 0;
    range.end = 3;
    const Revision rev = layer.addRevision(QStringLiteral("a"),
                                           QStringLiteral("alice"), range,
                                           QStringLiteral("new"),
                                           QStringLiteral("old"));

    SourceChange accepted;
    QVERIFY(layer.accept(rev.id, &accepted));
    QVERIFY(accepted.valid);
    QCOMPARE(accepted.pos, 0);
    QCOMPARE(accepted.removed, 3);
    QCOMPARE(accepted.inserted, QStringLiteral("new"));
    QCOMPARE(RevisionLayer::stateName(layer.revisions().first().state),
             QStringLiteral("accepted"));

    SourceChange reverted;
    QVERIFY(layer.reject(rev.id, &reverted));
    QVERIFY(reverted.valid);
    QCOMPARE(reverted.pos, 0);
    QCOMPARE(reverted.removed, 3);
    QCOMPARE(reverted.inserted, QStringLiteral("old"));
    QCOMPARE(RevisionLayer::stateName(layer.revisions().first().state),
             QStringLiteral("rejected"));

    SourceChange ignored;
    QVERIFY(!layer.reject(QStringLiteral("missing-id"), &ignored));
    QVERIFY(!ignored.valid);
}

void TestRevisionsV6::rejectAllDoesNotPolluteSource() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // canonical 源码只是一段普通文本；旁车层不应向其中写入任何修订宏。
    QString source = QStringLiteral("\\begin{document}Hello\\end{document}");
    const QString original = source;

    RevisionLayer layer(dir.path());
    SourceRange r1;
    r1.start = 15;
    r1.end = 20;
    layer.addRevision(QStringLiteral("a"), QStringLiteral("alice"), r1,
                      QStringLiteral("Hi"), QStringLiteral("Hello"));
    SourceRange r2;
    r2.start = 21;
    r2.end = 34;
    layer.addRevision(QStringLiteral("b"), QStringLiteral("bob"), r2,
                      QStringLiteral("World"), QStringLiteral("end"));
    layer.addComment(QStringLiteral("a"), QStringLiteral("Hello"),
                     QStringLiteral("carol"), QStringLiteral("check this"));
    QVERIFY(layer.save());

    QVector<SourceChange> changes;
    QCOMPARE(layer.rejectAll(&changes), 2);
    QCOMPARE(changes.size(), 0);   // 未应用的修订不需要源码回退

    QCOMPARE(source, original);
    QVERIFY(!source.contains(QStringLiteral("\\rev")));
    QVERIFY(!QFile::exists(QDir(dir.path()).filePath(QStringLiteral("source.tex"))));

    QFile file(layer.revisionsPath());
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString json = QString::fromUtf8(file.readAll());
    QVERIFY(!json.contains(QStringLiteral("revinsert")));
    QVERIFY(!json.contains(QStringLiteral("revdelete")));
}
QTEST_MAIN(TestRevisionsV6)
#include "test_revisions_v6.moc"
