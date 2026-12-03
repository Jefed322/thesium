#include <QtTest/QtTest>
#include <QFile>
#include <QIcon>
#include "DocumentModel.h"
#include "IncrementalParser.h"
#include "SourceMap.h"

using namespace paper;

/**
 * v5.1 可视化修复回归：
 *  - document 环境必须是安全环境，正文不得折叠为单个 Opaque
 *  - 导言区（宏包/标题/作者）不出现在可视化文本
 *  - 章节标题、正文、摘要内容在投影中可见
 *  - 逐字符映射仍然完整、无损
 */
class TestV51Visual : public QObject {
    Q_OBJECT

private slots:
    void fullThesisProjection();
    void inlineEditRoundtrip();
    void preambleNotFoldedIntoBody();
    void appIconResourcesAvailable();
};

static const QString kThesis = QStringLiteral(
    "\\documentclass[UTF8,a4paper,12pt]{ctexart}\n"
    "\\usepackage{amsmath,amssymb}\n"
    "\\geometry{left=2.5cm,right=2.5cm}\n"
    "\\title{水库浮游生物群落}\n"
    "\\author{张三}\n"
    "\\begin{document}\n"
    "\\maketitle\n"
    "\\section{引言}\n"
    "水库浮游生物群落格局是水生态学的核心问题。\n"
    "\\begin{abstract}\n"
    "本文研究时空格局。\n"
    "\\end{abstract}\n"
    "能量关系见 $E = mc^2$。引用 \\cite{ref1}。\n"
    "\\end{document}\n");

void TestV51Visual::fullThesisProjection() {
    DocumentModel doc(kThesis);
    const Projection& p = doc.project();

    // 正文可见（旧版这里只有一个黄色 Opaque 块）
    QVERIFY(p.viewText.contains(QStringLiteral("引言")));
    QVERIFY(p.viewText.contains(QStringLiteral("核心问题")));
    QVERIFY(p.viewText.contains(QStringLiteral("本文研究")));
    QVERIFY(p.viewText.contains(QStringLiteral("能量关系")));

    // 导言区与技术外壳不显示
    QVERIFY(!p.viewText.contains(QStringLiteral("documentclass")));
    QVERIFY(!p.viewText.contains(QStringLiteral("usepackage")));
    QVERIFY(!p.viewText.contains(QStringLiteral("begin{document}")));
    QVERIFY(!p.viewText.contains(QStringLiteral("begin{abstract}")));

    // 映射长度一致
    QCOMPARE(p.viewToSource.size(), p.viewText.size());
    QCOMPARE(p.sourceToView.size(), doc.source().size() + 1);
}

void TestV51Visual::inlineEditRoundtrip() {
    DocumentModel doc(kThesis);
    const Projection& p = doc.project();
    const int idx = p.viewText.indexOf(QStringLiteral("核心问题"));
    QVERIFY(idx >= 0);
    const int srcPos = doc.sourceMap().viewCursorToSource(idx);
    QCOMPARE(doc.source().mid(srcPos, 4), QStringLiteral("核心问题"));

    // 模拟可视化原位打字：把"核心问题"替换为"研究热点"
    QVERIFY(doc.applyViewEdit(idx, 0, QStringLiteral("研究热点")));
    QVERIFY(doc.source().contains(QStringLiteral("研究热点")));
    // canonical 结构未被破坏
    QVERIFY(doc.source().contains(QStringLiteral("\\begin{document}")));
    QVERIFY(doc.source().contains(QStringLiteral("\\end{document}")));
}

void TestV51Visual::preambleNotFoldedIntoBody() {
    // 仅导言区的文档：技术命令不可见（可残留空白换行），源码仍在且映射不错位
    const QString src = QStringLiteral(
        "\\documentclass{article}\n\\usepackage{amsmath}\n");
    DocumentModel doc(src);
    const Projection& p = doc.project();
    QVERIFY(!p.viewText.contains(QStringLiteral("documentclass")));
    QVERIFY(!p.viewText.contains(QStringLiteral("usepackage")));
    QVERIFY(p.viewText.trimmed().isEmpty());
    QCOMPARE(p.viewToSource.size(), p.viewText.size());
    QCOMPARE(p.sourceToView.size(), src.size() + 1);
    QCOMPARE(doc.source(), src);
}

void TestV51Visual::appIconResourcesAvailable() {
    // Logo 图标必须内嵌到 qrc，供窗口/任务栏使用（与磁盘路径无关）
    for (int n : {16, 32, 48, 64, 128, 256}) {
        const QString path = QStringLiteral(":/icons/paperstudio-%1.png").arg(n);
        QVERIFY2(QFile::exists(path), qPrintable(QStringLiteral("missing %1").arg(path)));
        QVERIFY2(!QIcon(path).isNull(), qPrintable(QStringLiteral("null icon %1").arg(path)));
    }
}

QTEST_MAIN(TestV51Visual)
#include "test_v51_visual.moc"
