#pragma once

#include <QDialog>
#include <QIcon>

#include "StyleManager.h"
#include "TemplateLibrary.h"

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTextBrowser;

namespace paper {

/**
 * 模板库与样式管理对话框：左侧选择模板/样式，右侧预览，
 * “套用”只修改对话框内的结果源码，由主窗口统一提交到撤销栈。
 */
class TemplateStyleDialog : public QDialog {
    Q_OBJECT

public:
    explicit TemplateStyleDialog(convert::TemplateLibrary* templates,
                                 convert::StyleManager* styles,
                                 const QString& currentSource,
                                 QWidget* parent = nullptr);

    QString resultSource() const { return m_resultSource; }
    bool changed() const { return m_changed; }

private slots:
    void onTemplateSelected();
    void onApplyTemplate();
    void onImportTemplate();
    void onNewFromTemplate();
    void onStyleSelected();
    void onApplyStyle();
    void onSaveStyle();

private:
    void refreshTemplates();
    void refreshTemplateCategories();
    void refreshStyles();
    void onOpenTemplateSource();
    convert::TemplateRecord currentTemplate() const;
    QIcon templateThumbnail(const convert::TemplateRecord& record) const;
    convert::StyleProfile formProfile() const;

    convert::TemplateLibrary* m_templates;
    convert::StyleManager* m_styles;
    QString m_resultSource;
    bool m_changed = false;

    QListWidget* m_templateList = nullptr;
    QLineEdit* m_templateSearch = nullptr;
    QComboBox* m_templateCategory = nullptr;
    QLabel* m_templateCount = nullptr;
    QPushButton* m_importTemplate = nullptr;
    QLabel* m_templateImage = nullptr;
    QLabel* m_templateName = nullptr;
    QLabel* m_templateMeta = nullptr;
    QLabel* m_templateDescription = nullptr;
    QLabel* m_templateSource = nullptr;
    QTextBrowser* m_templatePreview = nullptr;
    QPushButton* m_applyTemplate = nullptr;
    QPushButton* m_newFromTemplate = nullptr;
    QLabel* m_status = nullptr;

    QComboBox* m_styleCombo = nullptr;
    QLineEdit* m_styleName = nullptr;
    QLineEdit* m_fontFamily = nullptr;
    QSpinBox* m_fontSize = nullptr;
    QDoubleSpinBox* m_lineSpacing = nullptr;
    QSpinBox* m_topMargin = nullptr;
    QSpinBox* m_bottomMargin = nullptr;
    QSpinBox* m_leftMargin = nullptr;
    QSpinBox* m_rightMargin = nullptr;
    QLineEdit* m_bibStyle = nullptr;
    QPlainTextEdit* m_extraPreamble = nullptr;
    QTextBrowser* m_stylePreview = nullptr;
};

} // namespace paper
