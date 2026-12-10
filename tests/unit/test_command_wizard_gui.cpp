#include <QtTest/QtTest>

#include "CommandWizardDialog.h"
#include "SymbolPanel.h"
#include "WizardData.h"
#include "XlsxReader.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>

using namespace paper;

class TestCommandWizardGui : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void wizardGenerators();
    void tableParse();
    void xlsxRead();
    void symbolEntries();
    void dialogLegacyCompat();
    void dialogTabsAndConvert();
};

void TestCommandWizardGui::wizardGenerators() {
    WizardTable table = WizardData::makeTable({
        QStringList({QStringLiteral("方法"), QStringLiteral("样本量")}),
        QStringList({QStringLiteral("访谈"), QStringLiteral("24")})
    }, true);
    const QString latex = WizardData::table(table, QStringLiteral("研究方法"), QStringLiteral("tab:m"),
                                            WizardAlign::Center, true, false);
    QVERIFY(latex.contains(QStringLiteral("\\caption{研究方法}")));
    QVERIFY(latex.contains(QStringLiteral("\\begin{tabular}{cc}")));
    QVERIFY(latex.contains(QStringLiteral("\\toprule")));
    QVERIFY(latex.contains(QStringLiteral("访谈 & 24")));
    QVERIFY(latex.contains(QStringLiteral("\\bottomrule")));

    const QString img = WizardData::image(QStringLiteral("figs/fig-01.png"),
        QStringLiteral("0.8\\linewidth"), QStringLiteral("地貌"), QStringLiteral("fig:01"), true, true, false);
    QVERIFY(img.contains(QStringLiteral("\\includegraphics[width=0.8\\linewidth]{figs/fig-01.png}")));
    QVERIFY(img.contains(QStringLiteral("\\caption{地貌}")));

    QCOMPARE(WizardData::formula(QStringLiteral("E=mc^2"), WizardFormulaEnv::Inline),
             QStringLiteral("$E=mc^2$"));
    QVERIFY(WizardData::formula(QStringLiteral("E=mc^2"), WizardFormulaEnv::Equation)
                .contains(QStringLiteral("\\begin{equation}")));
    QCOMPARE(WizardData::citation({QStringLiteral("a2020"), QStringLiteral("b2021")}),
             QStringLiteral("\\cite{a2020,b2021}"));
    QCOMPARE(WizardData::escape(QStringLiteral("a_b%&")), QStringLiteral("a\\_b\\%\\&"));
}

void TestCommandWizardGui::tableParse() {
    const WizardTable t = WizardData::parseDelimited(
        QStringLiteral("方法\t样本量\n\"访,谈\"\t24\n"), QLatin1Char('\t'));
    QCOMPARE(t.rows.size(), 2);
    QCOMPARE(t.rows.at(0).size(), 2);
    QCOMPARE(t.rows.at(1).at(0), QStringLiteral("访,谈"));
}

void TestCommandWizardGui::xlsxRead() {
    const QString path = QStringLiteral(TEST_DATA_DIR) + QStringLiteral("/sample-table.xlsx");
    QVERIFY(QFileInfo::exists(path));
    QVector<QStringList> rows;
    QString error;
    QVERIFY2(XlsxReader::read(path, rows, error), qPrintable(error));
    QVERIFY(rows.size() >= 4);
    QCOMPARE(rows.first().size(), 7);
    QCOMPARE(rows.first().at(0), QStringLiteral("维度"));
    QCOMPARE(rows.first().at(6), QStringLiteral("Berger-Parker"));
    QCOMPARE(rows.at(1).at(2), QStringLiteral("2.31"));
}

void TestCommandWizardGui::symbolEntries() {
    const auto greek = SymbolPanel::entries(QStringLiteral("希腊字母"));
    QCOMPARE(greek.size(), 12);
    QCOMPARE(greek.first().note, QStringLiteral("阿尔法，角度或显著性水平"));
    QVERIFY(SymbolPanel::categories().size() == 8);
    QVERIFY(SymbolPanel::symbols(QStringLiteral("箭头")).contains(QStringLiteral("\\Rightarrow")));

    SymbolPanel panel;
    auto* search = panel.findChild<QLineEdit*>(QStringLiteral("symbolSearch"));
    QVERIFY(search != nullptr);
    search->setText(QStringLiteral("标准差"));
    const auto buttons = panel.findChildren<QPushButton*>(QStringLiteral("symbolButton"));
    QCOMPARE(buttons.size(), 1);
    QVERIFY(buttons.first()->text().contains(QStringLiteral("σ")));
    QVERIFY(buttons.first()->text().contains(QStringLiteral("标准差")));
}

void TestCommandWizardGui::dialogLegacyCompat() {
    CommandWizardDialog dialog;
    QCOMPARE(dialog.objectName(), QStringLiteral("commandWizardDialog"));
    auto* argument = dialog.findChild<QLineEdit*>(QStringLiteral("wizardArgument"));
    QVERIFY(argument != nullptr);
    auto* type = dialog.findChild<QComboBox*>(QStringLiteral("wizardType"));
    QVERIFY(type != nullptr);

    argument->setText(QStringLiteral("Sample Table"));
    dialog.regenerate();
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\begin{tabular}{ccc}")));
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\caption{Sample Table}")));

    type->setCurrentIndex(3);
    argument->setText(QStringLiteral("key2024"));
    QCOMPARE(dialog.generatedLatex(), QStringLiteral("\\cite{key2024}"));
}

void TestCommandWizardGui::dialogTabsAndConvert() {
    CommandWizardDialog dialog;
    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("wizardTabs"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->count(), 4);

    tabs->setCurrentIndex(2);
    auto* input = dialog.findChild<QPlainTextEdit*>(QStringLiteral("wizardFormulaInput"));
    QVERIFY(input != nullptr);
    input->setPlainText(QStringLiteral("E=\\frac{m}{c^2}"));
    QVERIFY(dialog.findChild<QTreeWidget*>(QStringLiteral("wizardFormulaTree")) != nullptr);
    auto* convert = dialog.findChild<QPushButton*>(QStringLiteral("wizardFormulaConvert"));
    QVERIFY(convert != nullptr);
    convert->click();
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\frac{m}{c^2}")));
    QVERIFY(dialog.generatedLatex().contains(QStringLiteral("\\begin{equation}")));

    tabs->setCurrentIndex(3);
    QVector<WizardCiteItem> items;
    items.append({QStringLiteral("zhang2023"), QStringLiteral("混合方法研究设计"), QStringLiteral("2023")});
    dialog.setCiteEntries(items);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("wizardCiteList"));
    QVERIFY(list != nullptr);
    QVERIFY(list->count() >= 1);
    auto* item = list->item(0);
    item->setCheckState(Qt::Checked);
    auto* citeConvert = dialog.findChild<QPushButton*>(QStringLiteral("wizardCiteConvert"));
    citeConvert->click();
    QCOMPARE(dialog.generatedLatex(), QStringLiteral("\\cite{zhang2023}"));
}

QTEST_MAIN(TestCommandWizardGui)
#include "test_command_wizard_gui.moc"
