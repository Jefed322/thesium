#include <QtTest>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalSpy>

#include "CompileLogPanel.h"
#include "CollaborationPanelDialog.h"

using namespace paper;

class TestCompileIssueCenter : public QObject {
    Q_OBJECT

private slots:
    void filtersAndCountsStructuredIssues() {
        CompileResult result;
        result.ok = false;
        result.durationMs = 42;
        result.log = QStringLiteral("raw latex log");
        CompileError error;
        error.kind = QStringLiteral("error");
        error.file = QStringLiteral("main.tex");
        error.line = 10;
        error.message = QStringLiteral("Undefined control sequence");
        result.errors.append(error);
        CompileError warning;
        warning.kind = QStringLiteral("warning");
        warning.file = QStringLiteral("main.tex");
        warning.line = 14;
        warning.message = QStringLiteral("Overfull \\hbox");
        result.errors.append(warning);

        CompileLogPanel panel;
        panel.setResult(result, 0);
        QCOMPARE(panel.errorCount(), 1);
        QCOMPARE(panel.warningCount(), 1);
        QCOMPARE(panel.visibleIssueCount(), 2);

        auto* list = panel.findChild<QListWidget*>(QStringLiteral("compileErrorList"));
        QVERIFY(list);
        QCOMPARE(list->count(), 2);

        auto* filter = panel.findChild<QComboBox*>(QStringLiteral("compileIssueFilter"));
        QVERIFY(filter);
        filter->setCurrentIndex(1);
        QCOMPARE(list->count(), 1);

        filter->setCurrentIndex(0);
        auto* search = panel.findChild<QLineEdit*>(QStringLiteral("compileIssueSearch"));
        QVERIFY(search);
        search->setText(QStringLiteral("Overfull"));
        QCOMPARE(list->count(), 1);
    }

    void collaborationPanelShowsSetupHintWhenUnconfigured() {
        paper::sync::CollaborationConfig config;
        paper::CollaborationPanelDialog dialog(config, QStringLiteral("doc-1"));
        auto* label = dialog.findChild<QLabel*>(QStringLiteral("collabConnectionLabel"));
        QVERIFY(label);
        QVERIFY(label->text().contains(QStringLiteral("协作未配置")));
        auto* refresh = dialog.findChild<QPushButton*>(QStringLiteral("collabRefreshButton"));
        QVERIFY(refresh);
        QVERIFY(!refresh->isEnabled());
    }

    void activationEmitsUserLine() {
        CompileResult result;
        result.ok = false;
        CompileError error;
        error.kind = QStringLiteral("error");
        error.line = 23;
        error.message = QStringLiteral("Missing $ inserted");
        result.errors.append(error);

        CompileLogPanel panel;
        panel.setResult(result, 3);  // 用户行 = 20
        QSignalSpy spy(&panel, &CompileLogPanel::errorActivated);
        auto* list = panel.findChild<QListWidget*>(QStringLiteral("compileErrorList"));
        QVERIFY(list);
        auto* item = list->item(0);
        QVERIFY(item);
        list->setCurrentItem(item);
        QVERIFY(QMetaObject::invokeMethod(&panel, "activateSelected", Qt::DirectConnection));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 20);
    }
};

QTEST_MAIN(TestCompileIssueCenter)
#include "test_v5_compile_panel.moc"
