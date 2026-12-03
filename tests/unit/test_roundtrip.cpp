#include <QtTest/QtTest>
#include "DocumentModel.h"
#include "SourceMap.h"
#include "AstNode.h"

using namespace paper;

class TestRoundtrip : public QObject {
    Q_OBJECT

private slots:
    void parseContinuous();
    void roundtripLossless();
    void opaquePreserved();
    void cursorStable();
    void incrementalStableIds();
    void viewEditFallsToSource();
    void placeholderProtected();
    void undoRedo();
};

void TestRoundtrip::parseContinuous() {
    const QString src = QStringLiteral("\\chapter{绪论}\n正文 $x^2$ 与 \\cite{a,b}。\n");
    DocumentModel doc(src);
    QVERIFY(doc.ast()->start == 0);
    QVERIFY(doc.ast()->end == src.size());

    int cursor = 0;
    bool ok = true;
    for (const auto& n : doc.ast()->children) {
        if (n->start != cursor) { ok = false; break; }
        cursor = n->end;
    }
    QVERIFY(ok);
    QCOMPARE(cursor, src.size());
}

void TestRoundtrip::roundtripLossless() {
    const QString src = QStringLiteral(
        "\\section{方法}\n\\textbf{重点}与公式 $E=mc^2$。引用 \\cite{key2020}。\n");
    DocumentModel doc(src);
    for (int i = 0; i < 20; ++i) {
        doc.sourceMap().rebuild();
    }
    QCOMPARE(doc.source(), src);  // 投影不改变 canonical
}

void TestRoundtrip::opaquePreserved() {
    const QString src = QStringLiteral(
        "\\section{方法}\n\\newcommand{\\my}[1]{#1}\n"
        "\\begin{tikzpicture}\n\\draw (0,0)--(1,1);\n\\end{tikzpicture}\n"
        "使用 \\unknown{a,b}。\n");
    DocumentModel doc(src);
    const Projection& p = doc.project();

    int opaqueCount = 0;
    for (const auto& n : doc.ast()->children) {
        if (n->isOpaqueLike()) ++opaqueCount;
    }
    QVERIFY(opaqueCount > 0);

    // opaque 节点在视图中原样显示
    for (const auto& n : doc.ast()->children) {
        if (n->isOpaqueLike() && p.anchors.contains(n->id)) {
            const Anchor a = p.anchors.value(n->id);
            const QString shown = p.viewText.mid(a.viewStart, a.viewEnd - a.viewStart);
            const QString raw = doc.source().mid(n->start, n->end - n->start);
            QCOMPARE(shown, raw);
        }
    }
}

void TestRoundtrip::cursorStable() {
    const QString src = QStringLiteral("\\section{测试}\n这是正文 $x^2$ 与引用 \\cite{k}。\n");
    DocumentModel doc(src);
    const Projection& p = doc.project();

    // 可见字符 source→view→source 必须 100% 稳定
    for (int so : p.viewToSource) {
        const int v = doc.sourceMap().sourceCursorToView(so);
        const int back = doc.sourceMap().viewCursorToSource(v);
        QCOMPARE(back, so);
    }
}

void TestRoundtrip::incrementalStableIds() {
    const QString src = QStringLiteral("\\section{一}\n第一段。\\section{二}\n第二段。\n");
    DocumentModel doc(src);
    QStringList before;
    for (const auto& n : doc.ast()->children) before.append(n->id);

    const int pos = src.size() / 2;
    doc.applyEdit(pos, 0, QStringLiteral("插入。"));

    QStringList after;
    for (const auto& n : doc.ast()->children) after.append(n->id);

    // 头部未受影响节点 id 复用
    int shared = 0;
    for (const QString& id : before) {
        if (after.contains(id)) ++shared;
    }
    QVERIFY(shared > 0);
    QVERIFY(doc.source().contains(QStringLiteral("插入。")));
    QCOMPARE(doc.ast()->end, doc.source().size());
}

void TestRoundtrip::viewEditFallsToSource() {
    DocumentModel doc(QStringLiteral("\\section{测试}\n这是正文内容。\n"));
    const Projection& p = doc.project();
    const int idx = p.viewText.indexOf(QStringLiteral("正文"));
    QVERIFY(idx >= 0);

    const int srcPos = doc.sourceMap().viewCursorToSource(idx);
    QCOMPARE(doc.source().mid(srcPos, 2), QStringLiteral("正文"));

    QVERIFY(doc.applyViewEdit(idx, 0, QStringLiteral("新的")));
    QVERIFY(doc.source().contains(QStringLiteral("新的正文")));
}

void TestRoundtrip::placeholderProtected() {
    DocumentModel doc(QStringLiteral("\\cite{key2020}"));
    const Projection& p = doc.project();
    QVERIFY(!p.anchors.isEmpty());
    const Anchor a = p.anchors.begin().value();

    QString err;
    QVERIFY(!doc.applyViewEdit(a.viewStart + 1, 1, QStringLiteral("x"), &err));
    QVERIFY(!err.isEmpty());
    QCOMPARE(doc.source(), QStringLiteral("\\cite{key2020}"));  // canonical 未被破坏
}

void TestRoundtrip::undoRedo() {
    DocumentModel doc(QStringLiteral("初始文本。"));
    doc.applyEdit(4, 0, QStringLiteral("插入"));
    QCOMPARE(doc.source(), QStringLiteral("初始文本插入。"));
    QVERIFY(doc.undo());
    QCOMPARE(doc.source(), QStringLiteral("初始文本。"));
    QVERIFY(doc.redo());
    QCOMPARE(doc.source(), QStringLiteral("初始文本插入。"));
}

QTEST_MAIN(TestRoundtrip)
#include "test_roundtrip.moc"
