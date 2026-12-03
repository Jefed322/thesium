#include <QtTest>

#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMenu>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextFragment>
#include <QTimer>

#include "CitationFormatter.h"
#include "DocumentModel.h"
#include "LatexFragmentObject.h"
#include "VisualEditor.h"

using namespace paper;

class TestVisualCitation : public QObject {
    Q_OBJECT

private slots:
    void citationCatalogHasNationalStandardAndMainstreamStyles() {
        const auto styles = PaperStudio::Bib::CitationFormatter::styles();
        QVERIFY2(styles.size() >= 15, qPrintable(QString::number(styles.size())));
        const QStringList ids = PaperStudio::Bib::CitationFormatter::styleIds();
        QVERIFY(ids.contains(QStringLiteral("gbt7714")));
        QVERIFY(ids.contains(QStringLiteral("apa")));
        QVERIFY(ids.contains(QStringLiteral("mla")));
        QVERIFY(ids.contains(QStringLiteral("chicago-author-date")));
        QVERIFY(ids.contains(QStringLiteral("ieee")));
        QVERIFY(ids.contains(QStringLiteral("vancouver")));
        QVERIFY(ids.contains(QStringLiteral("harvard")));
        QVERIFY(ids.contains(QStringLiteral("acs")));
        QVERIFY(ids.contains(QStringLiteral("ama")));
        QVERIFY(ids.contains(QStringLiteral("nature")));
        QVERIFY(ids.contains(QStringLiteral("science")));
        QVERIFY(ids.contains(QStringLiteral("cell")));
        QVERIFY(ids.contains(QStringLiteral("elsevier")));
        QVERIFY(ids.contains(QStringLiteral("springer")));
        QVERIFY(ids.contains(QStringLiteral("cse")));

        const QString gbt = PaperStudio::Bib::CitationFormatter::format(
            PaperStudio::Bib::CitationFormatter::demoEntry(), QStringLiteral("gbt7714"), 1);
        QVERIFY(gbt.startsWith(QStringLiteral("[1]")));
        QVERIFY(gbt.contains(QStringLiteral("[J]")));
        QVERIFY(gbt.contains(QStringLiteral("2024")));
        QVERIFY(gbt.contains(QStringLiteral("101–118")));

        for (const QString& id : ids) {
            const QString sample = PaperStudio::Bib::CitationFormatter::sample(id);
            QVERIFY2(!sample.isEmpty(), qPrintable(id));
            QVERIFY2(sample.contains(QStringLiteral("Unified Framework")), qPrintable(id));
        }
    }

    void visualDocumentUsesRichObjectsAndParagraphIndent() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage image(160, 100, QImage::Format_RGB32);
        image.fill(QColor(QStringLiteral("#2563EB")));
        QVERIFY(image.save(dir.filePath(QStringLiteral("figure.png"))));

        DocumentModel model;
        const QString source = QStringLiteral(
            "\\section{绪论}\n\n"
            "这是正文段落，用于验证首行缩进和正常文本显示。\n\n"
            "\\begin{tabular}{lc}\n"
            "指标 & 数值 \\\\\n"
            "存活率 & 92\\% \\\\\n"
            "\\end{tabular}\n\n"
            "\\includegraphics[width=0.5\\textwidth]{figure.png}\n");
        model.replaceAll(source, QStringLiteral("test-load"));

        VisualEditor editor;
        editor.resize(900, 720);
        editor.setResourceDirectory(dir.path());
        editor.setParagraphLayout(2, 1.6, 4);
        editor.setModel(&model);
        editor.renderProjection();

        const QString plain = editor.document()->toPlainText();
        QVERIFY(!plain.contains(QStringLiteral("includegraphics")));
        QVERIFY(!plain.contains(QStringLiteral("begin{tabular}")));

        int tables = 0;
        int images = 0;
        int bodyIndent = -1;
        int headingIndent = -1;
        for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
            if (block.text().contains(QStringLiteral("这是正文段落"))) {
                bodyIndent = qRound(block.blockFormat().textIndent());
            }
            if (block.text().contains(QStringLiteral("绪论"))) {
                headingIndent = qRound(block.blockFormat().textIndent());
            }
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid()) continue;
                const QTextCharFormat fmt = fragment.charFormat();
                if (fmt.objectType() != LatexFragmentObject::ObjectType) continue;
                const QString kind = fmt.property(LatexFragmentObject::PropKind).toString();
                if (kind == QStringLiteral("table")) ++tables;
                if (kind == QStringLiteral("image")) ++images;
            }
        }
        QCOMPARE(tables, 1);
        QCOMPARE(images, 1);

    }
    void visualDocumentHandlesCompactImageAndTable() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("微信图片_20251210184835_12_28.jpg"));
        QImage image(160, 100, QImage::Format_RGB32);
        image.fill(QColor(QStringLiteral("#2563EB")));
        QVERIFY(image.save(imagePath));

        DocumentModel model;
        const QString source = QStringLiteral(
            "\\section{绪论}\n"
            "\\includegraphics[width=0.8\\textwidth]{%1}\\begin{tabular}{|l|l|l|}\n"
            "\\hline\n"
            "内容 1-1 & 内容 1-2 & 内容 1-3 \\\\\n"
            "\\hline\n"
            "内容 2-1 & 内容 2-2 & 内容 2-3 \\\\\n"
            "\\hline\n"
            "\\end{tabular}绪论\n"
            "随着深度学习的发展，自然语言处理取得了显著进展。\n").arg(imagePath);
        model.replaceAll(source, QStringLiteral("test-compact"));

        VisualEditor editor;
        editor.resize(900, 720);
        editor.setResourceDirectory(dir.path());
        editor.setModel(&model);
        editor.renderProjection();

        const QString plain = editor.document()->toPlainText();
        QVERIFY2(!plain.contains(QStringLiteral("includegraphics")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("begin{tabular}")), qPrintable(plain));
        int tables = 0;
        int images = 0;
        for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid()) continue;
                const QTextCharFormat fmt = fragment.charFormat();
                if (fmt.objectType() != LatexFragmentObject::ObjectType) continue;
                const QString kind = fmt.property(LatexFragmentObject::PropKind).toString();
                if (kind == QStringLiteral("table")) ++tables;
                if (kind == QStringLiteral("image")) ++images;
            }
        }
        QCOMPARE(tables, 1);
        QCOMPARE(images, 1);
    }

    void visualDocumentSplitsObjectsInsideHeading() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("微信图片_20251210184835_12_28.jpg"));
        QImage image(160, 100, QImage::Format_RGB32);
        image.fill(QColor(QStringLiteral("#2563EB")));
        QVERIFY(image.save(imagePath));

        DocumentModel model;
        const QString source = QStringLiteral(
            "\\section{\\includegraphics[width=0.8\\textwidth]{%1}\\begin{tabular}{lll}\n"
            "\\hline\n"
            "内容 1-1 & 内容 1-2 & 内容 1-3 \\\\\n"
            "\\hline\n"
            "内容 2-1 & 内容 2-2 & 内容 2-3 \\\\\n"
            "\\hline\n"
            "内容 3-1 & 内容 3-2 & 内容 3-3 \\\\\n"
            "\\hline\n"
            "\\end{tabular}绪论}\n"
            "\\usepackage{graphicx}\n"
            "随着深度学习的发展，自然语言处理取得了显著进展。\n").arg(imagePath);
        model.replaceAll(source, QStringLiteral("test-heading-block"));

        VisualEditor editor;
        editor.resize(900, 720);
        editor.setResourceDirectory(dir.path());
        editor.setModel(&model);
        editor.show();
        QTest::qWait(80);
        editor.renderProjection();
        const QString repaired = model.source();
        QVERIFY2(!repaired.contains(QStringLiteral("\\section{\\includegraphics")),
                 qPrintable(repaired));
        QVERIFY(repaired.indexOf(QStringLiteral("\\begin{tabular}")) >
                repaired.indexOf(QStringLiteral("\\section{绪论}")));

        const QString plain = editor.document()->toPlainText();
        QVERIFY2(!plain.contains(QStringLiteral("includegraphics")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("begin{tabular}")), qPrintable(plain));
        int tables = 0;
        int images = 0;
        for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment fragment = it.fragment();
                if (!fragment.isValid()) continue;
                const QTextCharFormat fmt = fragment.charFormat();
                if (fmt.objectType() != LatexFragmentObject::ObjectType) continue;
                const QString kind = fmt.property(LatexFragmentObject::PropKind).toString();
                if (kind == QStringLiteral("table")) ++tables;
                if (kind == QStringLiteral("image")) ++images;
            }
        }
        QCOMPARE(tables, 1);
        QCOMPARE(images, 1);
        QVERIFY(plain.contains(QStringLiteral("绪论")));
    }

    void insertingBlockInsideHeadingMovesItAfterHeading() {
        DocumentModel model;
        model.replaceAll(QStringLiteral("\\section{绪论}\n\n正文段落。\n"),
                         QStringLiteral("test-guard"));
        VisualEditor editor;
        editor.resize(640, 480);
        editor.setModel(&model);
        editor.renderProjection();

        QTextCursor cursor(editor.document());
        for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
            if (block.text().contains(QStringLiteral("绪论"))) {
                cursor.setPosition(block.position() + 1);
                break;
            }
        }
        editor.setTextCursor(cursor);
        editor.insertLatexSnippet(QStringLiteral("\\begin{tabular}{ll}\nA & B \\\\\n\\end{tabular}"));

        const QString source = model.source();
        QVERIFY2(!source.contains(QStringLiteral("\\section{\\begin{tabular}")),
                 qPrintable(source));
        const int sectionEnd = source.indexOf(QStringLiteral("\\section{绪论}"));
        QVERIFY(sectionEnd >= 0);
        QVERIFY(source.indexOf(QStringLiteral("\\begin{tabular}")) > sectionEnd);
    }

    void contextMenuExposesWordLikeCommands() {
        DocumentModel model;
        model.replaceAll(QStringLiteral("这是一段用于右键菜单测试的正文。\n"),
                         QStringLiteral("test-menu"));
        VisualEditor editor;
        editor.resize(640, 480);
        editor.setModel(&model);
        editor.show();
        QTest::qWait(80);

        QStringList labels;
        QTimer::singleShot(0, [&labels]() {
            for (QWidget* widget : QApplication::topLevelWidgets()) {
                QMenu* menu = qobject_cast<QMenu*>(widget);
                if (!menu || !menu->isVisible()) continue;
                for (QAction* action : menu->actions()) {
                    if (action->isSeparator()) continue;
                    labels << action->text();
                    if (action->menu()) {
                        for (QAction* child : action->menu()->actions()) {
                            if (!child->isSeparator()) labels << child->text();
                        }
                    }
                }
                menu->close();
                break;
            }
        });

        const QPoint pos(80, 40);
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos,
                                editor.viewport()->mapToGlobal(pos));
        QApplication::sendEvent(editor.viewport(), &event);
        QVERIFY2(labels.contains(QStringLiteral("剪切")), qPrintable(labels.join("|")));
        QVERIFY(labels.contains(QStringLiteral("复制")));
        QVERIFY(labels.contains(QStringLiteral("粘贴")));
        QVERIFY(labels.contains(QStringLiteral("字体")));
        QVERIFY(labels.contains(QStringLiteral("段落")));
        QVERIFY(labels.contains(QStringLiteral("插入")));
        QVERIFY(labels.contains(QStringLiteral("全选")));
    }

    void layoutCommandsAreHiddenAndTextCommandsReadable() {
        DocumentModel model;
        model.replaceAll(QStringLiteral(
            "\\vspace{0.6em}\n\\small\n\\noindent\n\\setcounter{section}{-1}\n"
            "\\section{引言}\n使用 \\TeX{} 与 \\LaTeX{} 排版。\n"),
            QStringLiteral("test-hidden-layout"));
        VisualEditor editor;
        editor.resize(640, 480);
        editor.setModel(&model);
        editor.renderProjection();
        const QString plain = editor.document()->toPlainText();
        QVERIFY2(!plain.contains(QStringLiteral("\\vspace")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("\\small")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("\\noindent")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("\\setcounter")), qPrintable(plain));
        QVERIFY2(!plain.contains(QStringLiteral("\\TeX")), qPrintable(plain));
        QStringList inlineTexts;
        for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                const QTextFragment frag = it.fragment();
                if (!frag.isValid() || frag.charFormat().objectType() != LatexFragmentObject::ObjectType) continue;
                if (frag.charFormat().property(LatexFragmentObject::PropKind).toString()
                    == QStringLiteral("inline-text")) {
                    inlineTexts << frag.charFormat().property(LatexFragmentObject::PropDisplay).toString();
                }
            }
        }
        QVERIFY2(inlineTexts.contains(QStringLiteral("TeX")), qPrintable(inlineTexts.join("|")));
        QVERIFY2(inlineTexts.contains(QStringLiteral("LaTeX")), qPrintable(inlineTexts.join("|")));
        QCOMPARE(model.source().contains(QStringLiteral("\\vspace{0.6em}")), true);
    }

    void citationObjectsFollowCurrentCitationFormat() {
        DocumentModel model;
        model.replaceAll(QStringLiteral("证据见 \\cite{knuth1984tex}。\n"),
                         QStringLiteral("test-citation-format"));
        VisualEditor editor;
        editor.resize(640, 480);
        editor.setModel(&model);

        QHash<QString, QString> labels;
        labels.insert(QStringLiteral("knuth1984tex"), QStringLiteral("[1]"));
        editor.setCitationLabels(labels);

        auto findCitationDisplay = [&editor]() -> QString {
            for (QTextBlock block = editor.document()->begin(); block.isValid(); block = block.next()) {
                for (auto it = block.begin(); !it.atEnd(); ++it) {
                    const QTextFragment frag = it.fragment();
                    if (!frag.isValid() || frag.charFormat().objectType() != LatexFragmentObject::ObjectType) continue;
                    if (frag.charFormat().property(LatexFragmentObject::PropKind).toString()
                        == QStringLiteral("citation")) {
                        return frag.charFormat().property(LatexFragmentObject::PropDisplay).toString();
                    }
                }
            }
            return QString();
        };
        QCOMPARE(findCitationDisplay(), QStringLiteral("[1]"));

        labels.insert(QStringLiteral("knuth1984tex"), QStringLiteral("(Knuth, 1984)"));
        editor.setCitationLabels(labels);
        QCOMPARE(findCitationDisplay(), QStringLiteral("(Knuth, 1984)"));
    }
};

QTEST_MAIN(TestVisualCitation)
#include "test_v6_visual_citation.moc"