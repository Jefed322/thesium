#include <QtTest>
#include <QFile>
#include <QTemporaryDir>

#include "MacroEngine.h"
#include "SnippetManager.h"

using namespace paper;

class TestEditorMacros : public QObject {
    Q_OBJECT
private slots:
    void macroRecordReplay();
    void macroPersistence();
    void snippetExpansion();
    void snippetPersistence();
};

void TestEditorMacros::macroRecordReplay() {
    MacroEngine engine;
    engine.startRecording();
    QVERIFY(engine.isRecording());
    engine.recordInsert(QStringLiteral("\\section{"), 0);
    engine.recordInsert(QStringLiteral("Intro}"), 9);
    const Macro macro = engine.stopRecording(QStringLiteral("heading"));
    QCOMPARE(macro.name, QStringLiteral("heading"));
    QCOMPARE(macro.actions.size(), 2);
    QCOMPARE(engine.replay(QStringLiteral("body"), 0, QStringLiteral("heading")),
             QStringLiteral("\\section{Intro}body"));
}

void TestEditorMacros::macroPersistence() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("macros.json"));

    MacroEngine engine;
    engine.startRecording();
    engine.recordInsert(QStringLiteral("\\cite{key}"), 0);
    engine.stopRecording(QStringLiteral("cite"));
    QVERIFY(engine.save(path));

    MacroEngine restored;
    QVERIFY(restored.load(path));
    QCOMPARE(restored.macros().size(), 1);
    QCOMPARE(restored.replay(QString(), 0, QStringLiteral("cite")),
             QStringLiteral("\\cite{key}"));
}

void TestEditorMacros::snippetExpansion() {
    SnippetManager manager;
    QString expansion;
    int cursor = -1;
    QVERIFY(manager.expand(QStringLiteral("cite"), &expansion, &cursor));
    QCOMPARE(expansion, QStringLiteral("\\cite{}"));
    QCOMPARE(cursor, 6);
    QVERIFY(!manager.expand(QStringLiteral("unknown"), &expansion, &cursor));
}

void TestEditorMacros::snippetPersistence() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("snippets.json"));

    SnippetManager manager;
    QList<Snippet> snippets = manager.snippets();
    snippets.prepend({QStringLiteral("todo"), QStringLiteral("\\todo{}"), 6});
    manager.setSnippets(snippets);
    QVERIFY(manager.save(path));

    SnippetManager restored;
    QVERIFY(restored.load(path));
    QString expansion;
    int cursor = -1;
    QVERIFY(restored.expand(QStringLiteral("todo"), &expansion, &cursor));
    QCOMPARE(expansion, QStringLiteral("\\todo{}"));
    QCOMPARE(cursor, 6);
}

QTEST_MAIN(TestEditorMacros)
#include "test_editor_macros.moc"
