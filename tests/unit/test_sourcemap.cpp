#include <QtTest/QtTest>
#include "DocumentModel.h"

using namespace paper;

class TestSourceMap : public QObject {
    Q_OBJECT

private slots:
    void viewTextFoldsSyntax();
    void opaqueAnchorsAreExact();
    void placeholderManyToOne();
    void allSourceOffsetsMapped();
    void endOfSourceRoundtrip();
    void preambleRoundtripTolerant();
    void viewToSourceMatchesViewTextLength();
};

void TestSourceMap::viewTextFoldsSyntax() {
    // \chapter{} 命令外壳应在视图中折叠，仅显示标题文字
    DocumentModel doc(QStringLiteral("\\chapter{绪论}\n正文。"));
    const Projection& p = doc.project();
    QVERIFY(p.viewText.contains(QStringLiteral("绪论")));
    QVERIFY(!p.viewText.contains(QStringLiteral("\\chapter")));
    QVERIFY(p.viewText.contains(QStringLiteral("正文。")));
}

void TestSourceMap::opaqueAnchorsAreExact() {
    DocumentModel doc(QStringLiteral("\\mystery{a,b}尾"));
    const Projection& p = doc.project();
    bool found = false;
    for (auto it = p.anchors.constBegin(); it != p.anchors.constEnd(); ++it) {
        if (it.value().kind == RenderKind::Opaque) {
            const QString shown = p.viewText.mid(it.value().viewStart,
                it.value().viewEnd - it.value().viewStart);
            QVERIFY(shown.contains(QStringLiteral("\\mystery")));
            found = true;
        }
    }
    QVERIFY(found);
}

void TestSourceMap::placeholderManyToOne() {
    DocumentModel doc(QStringLiteral("\\cite{key2020}"));
    const Projection& p = doc.project();
    QVERIFY(!p.anchors.isEmpty());
    const Anchor a = p.anchors.begin().value();
    QCOMPARE(a.kind, RenderKind::Placeholder);
    // 占位节点多个视图字符映射到同一源码 offset
    QVERIFY(a.viewEnd - a.viewStart > 1);
    const int so0 = p.viewToSource.value(a.viewStart);
    const int so1 = p.viewToSource.value(a.viewStart + 1);
    QCOMPARE(so0, so1);
}

void TestSourceMap::allSourceOffsetsMapped() {
    DocumentModel doc(QStringLiteral("\\section{测试}\n正文 $x^2$。%注释\n"));
    const Projection& p = doc.project();
    QCOMPARE(p.sourceToView.size(), doc.source().size() + 1);
    for (int so = 0; so < doc.source().size(); ++so) {
        QVERIFY(p.sourceToView.at(so) >= 0);
        QVERIFY(p.sourceToView.at(so) <= p.viewText.size());
    }
    QCOMPARE(p.sourceToView.last(), p.viewText.size());
}

void TestSourceMap::endOfSourceRoundtrip() {
    const QString src = QStringLiteral("\\documentclass{article}\n"
                                       "\\begin{document}\n正文末尾。\n"
                                       "\\end{document}\n");
    DocumentModel doc(src);
    const SourceMap& map = doc.sourceMap();
    QVERIFY(map.cursorRoundtripStable(src.size()));
    QCOMPARE(map.viewCursorToSource(map.sourceCursorToView(src.size())), src.size());
}

void TestSourceMap::preambleRoundtripTolerant() {
    const QString src = QStringLiteral("\\documentclass{ctexart}\n"
                                       "\\usepackage{amsmath}\n"
                                       "\\begin{document}\n正文。\n"
                                       "\\end{document}\n");
    DocumentModel doc(src);
    const SourceMap& map = doc.sourceMap();
    // 导言区被折叠，但往返必须容忍“同一隐藏区间”，不得误判为冲突。
    QVERIFY(map.cursorRoundtripStable(5));
    QVERIFY(map.cursorRoundtripStable(27));
}

void TestSourceMap::viewToSourceMatchesViewTextLength() {
    const QString src = QStringLiteral("\\section{测试}\n正文 $x^2$。%注释\n");
    DocumentModel doc(src);
    const Projection& p = doc.project();
    QCOMPARE(p.viewToSource.size(), p.viewText.size());
}

QTEST_MAIN(TestSourceMap)
#include "test_sourcemap.moc"
