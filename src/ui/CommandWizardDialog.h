#pragma once

#include <QDialog>
#include <QString>
#include <QVector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTreeWidget;

namespace paper {

struct WizardCiteItem {
    QString key;
    QString title;
    QString year;
};

/** TeXstudio 风格命令向导：表格 / 图片 / 公式 / 引用，四页签各自导入并生成 LaTeX。 */
class CommandWizardDialog : public QDialog {
    Q_OBJECT
public:
    explicit CommandWizardDialog(QWidget* parent = nullptr);

    /** 当前页签生成的 LaTeX。 */
    QString generatedLatex() const;
    /** 依据当前输入重新生成 LaTeX 与预览。 */
    void regenerate();

    /** 注入当前 .tex 所在目录，用于计算图片相对路径。 */
    void setBaseDirectory(const QString& dir);
    /** 注入文献库条目快照（只读取，不写盘）。 */
    void setCiteEntries(const QVector<WizardCiteItem>& entries);

private Q_SLOTS:
    void onTypeChanged(int index);
    void chooseTableFile();
    void chooseImageFile();
    void onTablePasteChanged();
    void onTableOptionChanged();
    void onImageOptionChanged();
    void onFormulaTextChanged();
    void insertStructure(const QString& latex);
    void applyTable();
    void applyImage();
    void applyFormula();
    void applyCitation();
    void copyLatex();
    void filterCitations(const QString& text);
    void onCiteSelectionChanged();

private:
    void buildUi();
    void buildTableTab();
    void buildImageTab();
    void buildFormulaTab();
    void buildCiteTab();
    void loadTableFile(const QString& path);
    void loadImageFile(const QString& path);
    void refreshCiteList();
    void setStatus(const QString& message, bool error = false);
    QString currentLatex() const;
    void setCurrentLatex(const QString& latex);
    QString relativeImagePath(const QString& absolutePath) const;

    QTabWidget* m_tabs = nullptr;
    QTableWidget* m_tablePreview = nullptr;
    QLabel* m_tableInfo = nullptr;
    QPlainTextEdit* m_paste = nullptr;
    QLineEdit* m_tableCaption = nullptr;
    QLineEdit* m_tableLabel = nullptr;
    QComboBox* m_tableAlign = nullptr;
    QCheckBox* m_tableHeader = nullptr;
    QCheckBox* m_booktabs = nullptr;
    QCheckBox* m_tableScale = nullptr;
    QPlainTextEdit* m_tableCode = nullptr;

    QLabel* m_imagePreview = nullptr;
    QLabel* m_imageInfo = nullptr;
    QLineEdit* m_imageWidth = nullptr;
    QLineEdit* m_imageCaption = nullptr;
    QLineEdit* m_imageLabel = nullptr;
    QCheckBox* m_imageCentered = nullptr;
    QCheckBox* m_imageFloat = nullptr;
    QPlainTextEdit* m_imageCode = nullptr;

    QPlainTextEdit* m_formulaInput = nullptr;
    QTreeWidget* m_formulaTree = nullptr;
    QComboBox* m_formulaEnv = nullptr;
    QPlainTextEdit* m_formulaCode = nullptr;

    QLineEdit* m_citeSearch = nullptr;
    QListWidget* m_citeList = nullptr;
    QLabel* m_citeChips = nullptr;
    QPlainTextEdit* m_citeCode = nullptr;

    QLabel* m_status = nullptr;

    // 兼容旧接口的历史控件与状态（保持对象名与语义）
    QComboBox* m_type = nullptr;
    QLineEdit* m_argument = nullptr;
    QSpinBox* m_rows = nullptr;
    QSpinBox* m_cols = nullptr;
    QString m_generated;
    QString m_baseDir;
    QVector<WizardCiteItem> m_citeEntries;
    QStringList m_selectedKeys;
    QString m_loadedTablePath;
    QString m_loadedImagePath;
    bool m_updating = false;
};

} // namespace paper
