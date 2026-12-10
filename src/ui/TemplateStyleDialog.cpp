#include "TemplateStyleDialog.h"
#include "ui/Theme.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QListView>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>

namespace paper {

namespace {

QPixmap placeholderImage(const convert::TemplateRecord& record, const QSize& size) {
    QPixmap canvas(size);
    canvas.fill(QColor(QStringLiteral("#F8FAFC")));
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(QStringLiteral("#CBD5E1")), 1));
    painter.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 8, 8);

    QLinearGradient gradient(0, 0, size.width(), size.height());
    gradient.setColorAt(0, QColor(QStringLiteral("#E0EAFF")));
    gradient.setColorAt(1, QColor(QStringLiteral("#F1F5F9")));
    painter.setBrush(gradient);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(QRectF(10, 10, size.width() - 20, size.height() - 20), 6, 6);

    QFont title = painter.font();
    title.setPointSize(size.width() > 300 ? 13 : 9);
    title.setBold(true);
    painter.setFont(title);
    painter.setPen(QColor(QStringLiteral("#1E293B")));
    const QString org = record.org.isEmpty() ? record.category : record.org;
    painter.drawText(QRect(18, 18, size.width() - 36, size.height() / 2),
                     Qt::AlignCenter, org);
    QFont sub = painter.font();
    sub.setPointSize(size.width() > 300 ? 9 : 8);
    sub.setBold(false);
    painter.setFont(sub);
    painter.setPen(QColor(QStringLiteral("#64748B")));
    painter.drawText(QRect(18, size.height() / 2, size.width() - 36, size.height() / 3),
                     Qt::AlignCenter, record.org.isEmpty() ? QStringLiteral("内置模板")
                                                            : QStringLiteral("Thesium 内置起始稿"));
    return canvas;
}

QPixmap fittedPreview(const convert::TemplateRecord& record, const QSize& size) {
    if (!record.previewPath.isEmpty()) {
        const QPixmap source(record.previewPath);
        if (!source.isNull()) {
            QPixmap canvas(size);
            canvas.fill(QColor(QStringLiteral("#FFFFFF")));
            QPainter painter(&canvas);
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.setPen(QPen(QColor(QStringLiteral("#E2E8F0")), 1));
            painter.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1, size.height() - 1), 6, 6);
            QPixmap display = source;
            if (size.width() < 300 && source.height() > source.width()) {
                display = source.copy(0, 0, source.width(),
                                      qMax(1, int(source.height() * 0.32)));
            }
            const QPixmap scaled = display.scaled(size - QSize(8, 8), Qt::KeepAspectRatio,
                                                  Qt::SmoothTransformation);
            painter.drawPixmap((size.width() - scaled.width()) / 2,
                               (size.height() - scaled.height()) / 2, scaled);
            return canvas;
        }
    }
    return placeholderImage(record, size);
}

} // namespace

TemplateStyleDialog::TemplateStyleDialog(convert::TemplateLibrary* templates,
                                         convert::StyleManager* styles,
                                         const QString& currentSource,
                                         QWidget* parent)
    : QDialog(parent),
      m_templates(templates),
      m_styles(styles),
      m_resultSource(currentSource) {
    setWindowTitle(QStringLiteral("模板库与样式"));
    resize(1120, 760);

    auto* root = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);
    root->addWidget(tabs, 1);

    // 模板画廊
    auto* templateTab = new QWidget(tabs);
    auto* templateRoot = new QVBoxLayout(templateTab);
    templateRoot->setContentsMargins(12, 12, 12, 8);

    auto* filterRow = new QHBoxLayout();
    m_templateSearch = new QLineEdit(templateTab);
    m_templateSearch->setObjectName(QStringLiteral("templateSearch"));
    m_templateSearch->setPlaceholderText(QStringLiteral("搜索学校、模板名称或关键词…"));
    m_templateSearch->setClearButtonEnabled(true);
    m_templateCategory = new QComboBox(templateTab);
    m_templateCategory->setObjectName(QStringLiteral("templateCategory"));
    m_templateCategory->setMinimumWidth(150);
    m_templateCount = new QLabel(templateTab);
    m_templateCount->setObjectName(QStringLiteral("templateCount"));
    m_templateCount->setStyleSheet(theme::recolor(QStringLiteral("color:#64748B;")));
    filterRow->addWidget(m_templateSearch, 1);
    filterRow->addWidget(new QLabel(QStringLiteral("分类"), templateTab));
    filterRow->addWidget(m_templateCategory);
    filterRow->addWidget(m_templateCount);
    m_importTemplate = new QPushButton(QStringLiteral("导入模板…"), templateTab);
    m_importTemplate->setObjectName(QStringLiteral("importTemplate"));
    m_importTemplate->setToolTip(QStringLiteral("从外部 .tex 文件导入到模板库"));
    filterRow->addWidget(m_importTemplate);
    templateRoot->addLayout(filterRow);

    auto* contentRow = new QHBoxLayout();
    contentRow->setSpacing(14);

    m_templateList = new QListWidget(templateTab);
    m_templateList->setObjectName(QStringLiteral("templateGallery"));
    m_templateList->setViewMode(QListView::IconMode);
    m_templateList->setFlow(QListView::LeftToRight);
    m_templateList->setWrapping(true);
    m_templateList->setMovement(QListView::Static);
    m_templateList->setResizeMode(QListView::Adjust);
    m_templateList->setGridSize(QSize(196, 152));
    m_templateList->setIconSize(QSize(180, 92));
    m_templateList->setSpacing(6);
    m_templateList->setUniformItemSizes(true);
    m_templateList->setWordWrap(true);
    m_templateList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_templateList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_templateList->setMinimumWidth(420);
    m_templateList->setMaximumWidth(455);
    m_templateList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_templateList->setStyleSheet(theme::recolor(QStringLiteral(
        "QListWidget{background:#F8FAFC;border:1px solid #E2E8F0;border-radius:10px;padding:6px;}"
        "QListWidget::item{border-radius:8px;padding:4px;color:#0F172A;}"
        "QListWidget::item:selected{background:#DBEAFE;color:#0F172A;}")));
    contentRow->addWidget(m_templateList, 0);

    auto* detail = new QFrame(templateTab);
    detail->setObjectName(QStringLiteral("templateDetailCard"));
    detail->setStyleSheet(theme::recolor(QStringLiteral(
        "QFrame#templateDetailCard{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:10px;}")));
    auto* detailLayout = new QVBoxLayout(detail);
    detailLayout->setContentsMargins(18, 14, 18, 14);
    detailLayout->setSpacing(8);

    m_templateImage = new QLabel(detail);
    m_templateImage->setObjectName(QStringLiteral("templatePreviewImage"));
    m_templateImage->setAlignment(Qt::AlignCenter);
    m_templateImage->setMinimumHeight(285);
    m_templateImage->setStyleSheet(theme::recolor(QStringLiteral("background:#F8FAFC;border-radius:8px;")));
    detailLayout->addWidget(m_templateImage);

    m_templateName = new QLabel(detail);
    m_templateName->setObjectName(QStringLiteral("templateDetailName"));
    m_templateName->setWordWrap(true);
    m_templateName->setStyleSheet(theme::recolor(QStringLiteral("font-size:18px;font-weight:700;color:#0F172A;")));
    detailLayout->addWidget(m_templateName);

    m_templateMeta = new QLabel(detail);
    m_templateMeta->setObjectName(QStringLiteral("templateDetailMeta"));
    m_templateMeta->setWordWrap(true);
    m_templateMeta->setStyleSheet(theme::recolor(QStringLiteral("color:#64748B;")));
    detailLayout->addWidget(m_templateMeta);

    m_templateDescription = new QLabel(detail);
    m_templateDescription->setObjectName(QStringLiteral("templateDetailDescription"));
    m_templateDescription->setWordWrap(true);
    m_templateDescription->setStyleSheet(theme::recolor(QStringLiteral("color:#334155;line-height:1.45;")));
    detailLayout->addWidget(m_templateDescription);

    m_templateSource = new QLabel(detail);
    m_templateSource->setObjectName(QStringLiteral("templateSourceLink"));
    m_templateSource->setTextFormat(Qt::RichText);
    m_templateSource->setOpenExternalLinks(false);
    m_templateSource->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_templateSource->setStyleSheet(theme::recolor(QStringLiteral("color:#2563EB;")));
    detailLayout->addWidget(m_templateSource);
    connect(m_templateSource, &QLabel::linkActivated,
            this, [](const QString& link) { QDesktopServices::openUrl(QUrl(link)); });

    auto* sourceBox = new QGroupBox(QStringLiteral("模板源码（内置起始稿）"), detail);
    auto* sourceLayout = new QVBoxLayout(sourceBox);
    sourceLayout->setContentsMargins(8, 8, 8, 8);
    m_templatePreview = new QTextBrowser(sourceBox);
    m_templatePreview->setObjectName(QStringLiteral("templateSourcePreview"));
    m_templatePreview->setMinimumHeight(120);
    m_templatePreview->setMaximumHeight(150);
    m_templatePreview->setStyleSheet(theme::recolor(QStringLiteral("font-family:Consolas,'Cascadia Mono',monospace;font-size:10px;")));
    sourceLayout->addWidget(m_templatePreview);
    detailLayout->addWidget(sourceBox, 1);

    auto* detailButtons = new QHBoxLayout();
    m_applyTemplate = new QPushButton(QStringLiteral("只套用导言区（保留正文）"), detail);
    m_applyTemplate->setObjectName(QStringLiteral("applyTemplate"));
    m_newFromTemplate = new QPushButton(QStringLiteral("从模板新建整篇"), detail);
    m_newFromTemplate->setObjectName(QStringLiteral("newFromTemplate"));
    m_newFromTemplate->setToolTip(
        QStringLiteral("识别当前正文结构，按所选模板匹配替换并保留原有内容"));
    m_newFromTemplate->setStyleSheet(theme::recolor(QStringLiteral(
        "QPushButton{background:#2563EB;color:#FFFFFF;border:none;border-radius:6px;padding:8px 16px;font-weight:600;}"
        "QPushButton:hover{background:#1D4ED8;}")));
    detailButtons->addStretch(1);
    detailButtons->addWidget(m_applyTemplate);
    detailButtons->addWidget(m_newFromTemplate);
    detailLayout->addLayout(detailButtons);

    contentRow->addWidget(detail, 1);
    templateRoot->addLayout(contentRow, 1);

    auto* templateNote = new QLabel(QStringLiteral(
        "模板目录来自 <a href=\"https://github.com/supresu/Latex-Templates\">supresu/Latex-Templates</a>。"
        "内置内容是可编辑的起始稿，官方排版文件请通过来源链接获取。"), templateTab);
    templateNote->setWordWrap(true);
    templateNote->setTextFormat(Qt::RichText);
    templateNote->setOpenExternalLinks(true);
    templateNote->setStyleSheet(theme::recolor(QStringLiteral("color:#64748B;font-size:11px;")));
    templateRoot->addWidget(templateNote);
    tabs->addTab(templateTab, QStringLiteral("模板库"));

    // 样式页
    auto* styleTab = new QWidget(tabs);
    auto* styleRoot = new QVBoxLayout(styleTab);
    auto* formRow = new QHBoxLayout();
    auto* form = new QFormLayout();
    m_styleCombo = new QComboBox(styleTab);
    form->addRow(QStringLiteral("样式"), m_styleCombo);
    m_styleName = new QLineEdit(styleTab);
    form->addRow(QStringLiteral("名称"), m_styleName);
    m_fontFamily = new QLineEdit(styleTab);
    form->addRow(QStringLiteral("正文字体"), m_fontFamily);
    m_fontSize = new QSpinBox(styleTab);
    m_fontSize->setRange(8, 24);
    form->addRow(QStringLiteral("字号 (pt)"), m_fontSize);
    m_lineSpacing = new QDoubleSpinBox(styleTab);
    m_lineSpacing->setRange(0.8, 3.0);
    m_lineSpacing->setSingleStep(0.05);
    form->addRow(QStringLiteral("行距"), m_lineSpacing);
    m_topMargin = new QSpinBox(styleTab);
    m_bottomMargin = new QSpinBox(styleTab);
    m_leftMargin = new QSpinBox(styleTab);
    m_rightMargin = new QSpinBox(styleTab);
    for (QSpinBox* spin : { m_topMargin, m_bottomMargin, m_leftMargin, m_rightMargin }) {
        spin->setRange(10, 60);
        spin->setSuffix(QStringLiteral(" mm"));
    }
    form->addRow(QStringLiteral("上边距"), m_topMargin);
    form->addRow(QStringLiteral("下边距"), m_bottomMargin);
    form->addRow(QStringLiteral("左边距"), m_leftMargin);
    form->addRow(QStringLiteral("右边距"), m_rightMargin);
    m_bibStyle = new QLineEdit(styleTab);
    form->addRow(QStringLiteral("参考文献样式"), m_bibStyle);
    m_extraPreamble = new QPlainTextEdit(styleTab);
    m_extraPreamble->setMaximumHeight(110);
    form->addRow(QStringLiteral("附加导言区"), m_extraPreamble);
    formRow->addLayout(form, 1);

    m_stylePreview = new QTextBrowser(styleTab);
    formRow->addWidget(m_stylePreview, 1);
    styleRoot->addLayout(formRow, 1);

    auto* styleButtons = new QHBoxLayout();
    auto* applyStyle = new QPushButton(QStringLiteral("套用样式"), styleTab);
    auto* saveStyle = new QPushButton(QStringLiteral("保存为新样式"), styleTab);
    styleButtons->addWidget(applyStyle);
    styleButtons->addWidget(saveStyle);
    styleButtons->addStretch(1);
    styleRoot->addLayout(styleButtons);
    tabs->addTab(styleTab, QStringLiteral("样式管理"));

    m_status = new QLabel(this);
    root->addWidget(m_status);

    auto* buttons = new QDialogButtonBox(this);
    auto* cancelButton = buttons->addButton(QStringLiteral("取消"), QDialogButtonBox::RejectRole);
    auto* applyButton = buttons->addButton(QStringLiteral("应用并关闭"), QDialogButtonBox::AcceptRole);
    applyButton->setObjectName(QStringLiteral("applyAndClose"));
    applyButton->setMinimumWidth(108);
    cancelButton->setMinimumWidth(72);
    root->addWidget(buttons);

    // 之前只有 RejectRole 的“关闭”，主窗口因此永远收不到 Accepted，套用结果不会提交。
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(applyButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_templateList, &QListWidget::currentRowChanged,
            this, &TemplateStyleDialog::onTemplateSelected);
    connect(m_styleCombo, qOverload<int>(&QComboBox::currentIndexChanged),
            this, &TemplateStyleDialog::onStyleSelected);
    connect(m_applyTemplate, &QPushButton::clicked,
            this, &TemplateStyleDialog::onApplyTemplate);
    connect(m_importTemplate, &QPushButton::clicked,
            this, &TemplateStyleDialog::onImportTemplate);
    connect(m_newFromTemplate, &QPushButton::clicked,
            this, &TemplateStyleDialog::onNewFromTemplate);
    connect(m_templateSearch, &QLineEdit::textChanged,
            this, [this]() { refreshTemplates(); });
    connect(m_templateCategory, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this]() { refreshTemplates(); });
    connect(applyStyle, &QPushButton::clicked,
            this, &TemplateStyleDialog::onApplyStyle);
    connect(saveStyle, &QPushButton::clicked,
            this, &TemplateStyleDialog::onSaveStyle);

    refreshTemplateCategories();
    refreshTemplates();
    refreshStyles();
}

void TemplateStyleDialog::refreshTemplateCategories() {
    if (!m_templateCategory) return;
    const QSignalBlocker blocker(m_templateCategory);
    m_templateCategory->clear();
    m_templateCategory->addItem(QStringLiteral("全部模板"), QString());
    const QStringList preferred = {
        QStringLiteral("学位论文"), QStringLiteral("简历 / CV"),
        QStringLiteral("期刊"), QStringLiteral("报告"), QStringLiteral("用户模板")
    };
    QSet<QString> known;
    if (m_templates) {
        for (const convert::TemplateRecord& record : m_templates->templates()) {
            if (!record.category.isEmpty()) known.insert(record.category);
        }
    }
    for (const QString& category : preferred) {
        if (known.contains(category)) m_templateCategory->addItem(category, category);
    }
    QStringList extras = known.values();
    extras.sort();
    for (const QString& category : extras) {
        if (preferred.contains(category)) continue;
        m_templateCategory->addItem(category, category);
    }
    m_templateCategory->setCurrentIndex(0);
}

void TemplateStyleDialog::refreshTemplates() {
    if (!m_templateList) return;
    QString keepId;
    if (QListWidgetItem* item = m_templateList->currentItem()) {
        keepId = item->data(Qt::UserRole).toString();
    }
    m_templateList->clear();
    const QString query = m_templateSearch ? m_templateSearch->text().trimmed() : QString();
    const QString category = m_templateCategory
        ? m_templateCategory->currentData().toString() : QString();
    int count = 0;
    if (m_templates) {
        for (const convert::TemplateRecord& record : m_templates->templates()) {
            if (!category.isEmpty() && record.category != category) continue;
            if (!query.isEmpty()) {
                const QString haystack = record.name + QStringLiteral("\n") + record.org
                    + QStringLiteral("\n") + record.description + QStringLiteral("\n")
                    + record.category;
                if (!haystack.contains(query, Qt::CaseInsensitive)) continue;
            }
            auto* item = new QListWidgetItem(templateThumbnail(record), record.name,
                                             m_templateList);
            item->setData(Qt::UserRole, record.id);
            item->setToolTip(record.description);
            item->setSizeHint(QSize(184, 142));
            item->setTextAlignment(Qt::AlignHCenter | Qt::AlignBottom);
            ++count;
        }
    }
    if (m_templateCount) {
        m_templateCount->setText(QStringLiteral("模板库：%1 个").arg(count));
    }
    if (count == 0) {
        m_templateName->setText(QStringLiteral("没有匹配的模板"));
        m_templateMeta->clear();
        m_templateDescription->setText(QStringLiteral("尝试更换分类或清空搜索关键词。"));
        m_templateSource->clear();
        m_templatePreview->clear();
        m_templateImage->setPixmap(placeholderImage(convert::TemplateRecord(),
                                                     QSize(430, 280)));
    m_applyTemplate->setEnabled(false);
    m_newFromTemplate->setEnabled(false);
    if (m_status) m_status->setText(QStringLiteral("模板库中没有匹配项，可导入外部模板后再试"));
    return;
}
    int target = 0;
    for (int row = 0; row < m_templateList->count(); ++row) {
        if (m_templateList->item(row)->data(Qt::UserRole).toString() == keepId) {
            target = row;
            break;
        }
    }
    m_templateList->setCurrentRow(target);
}

QIcon TemplateStyleDialog::templateThumbnail(const convert::TemplateRecord& record) const {
    return QIcon(fittedPreview(record, QSize(188, 104)));
}

convert::TemplateRecord TemplateStyleDialog::currentTemplate() const {
    if (!m_templates || !m_templateList) return convert::TemplateRecord();
    QListWidgetItem* item = m_templateList->currentItem();
    if (!item) return convert::TemplateRecord();
    return m_templates->find(item->data(Qt::UserRole).toString());
}

void TemplateStyleDialog::onTemplateSelected() {
    const convert::TemplateRecord record = currentTemplate();
    if (record.id.isEmpty()) return;
    m_templateImage->setPixmap(fittedPreview(record, QSize(430, 280)));
    m_templateName->setText(record.name);
    QString meta = record.org.isEmpty() ? record.category : record.org;
    if (!record.category.isEmpty() && !meta.contains(record.category)) {
        meta += QStringLiteral(" · ") + record.category;
    }
    if (!record.license.isEmpty()) meta += QStringLiteral(" · 许可：") + record.license;
    if (!record.language.isEmpty()) {
        meta += record.language == QStringLiteral("en")
            ? QStringLiteral(" · 英文") : QStringLiteral(" · 中文");
    }
    if (!record.previewPath.isEmpty()) meta += QStringLiteral(" · 起始稿首页预览");
    m_templateMeta->setText(meta);
    m_templateDescription->setText(record.description);
    if (record.sourceUrl.isEmpty()) {
        m_templateSource->setText(QStringLiteral("<span style='color:#64748B'>未提供官方来源</span>"));
        m_templateSource->setToolTip(QString());
        m_templateSource->setProperty("sourceUrl", QVariant());
    } else {
        m_templateSource->setText(QStringLiteral("<a href=\"%1\">打开官方模板来源 ↗</a>")
                                      .arg(record.sourceUrl.toHtmlEscaped()));
        m_templateSource->setToolTip(record.sourceUrl);
        m_templateSource->setProperty("sourceUrl", record.sourceUrl);
    }
    m_templatePreview->setPlainText(record.content);
    m_applyTemplate->setEnabled(!record.content.isEmpty());
    m_newFromTemplate->setEnabled(!record.content.isEmpty());
}

void TemplateStyleDialog::onOpenTemplateSource() {
    if (!m_templateSource) return;
    const QString url = m_templateSource->property("sourceUrl").toString();
    if (!url.isEmpty()) QDesktopServices::openUrl(QUrl(url));
}

void TemplateStyleDialog::onApplyTemplate() {
    const convert::TemplateRecord record = currentTemplate();
    if (record.id.isEmpty()) return;
    m_resultSource = convert::TemplateLibrary::apply(m_resultSource, record);
    m_changed = true;
    m_status->setText(QStringLiteral("已套用导言区：") + record.name
                      + QStringLiteral("（正文保留，关闭后提交到撤销栈）"));
}

void TemplateStyleDialog::onImportTemplate() {
    if (!m_templates) return;
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入外部模板到模板库"), QString(),
        QStringLiteral("LaTeX 模板 (*.tex);;所有文件 (*.*)"));
    if (path.isEmpty()) return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("导入模板失败"), file.errorString());
        return;
    }
    const QString content = QString::fromUtf8(file.readAll());
    file.close();
    if (content.trimmed().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("导入模板失败"),
                             QStringLiteral("该 .tex 文件为空"));
        return;
    }

    QString name = QFileInfo(path).completeBaseName();
    for (const QString& line : content.split('\n')) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("% name:"))) {
            name = trimmed.mid(7).trimmed();
            break;
        }
    }
    QString error;
    if (!m_templates->addUserTemplate(name, content, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入模板失败"), error);
        return;
    }

    refreshTemplateCategories();
    m_templateCategory->setCurrentIndex(0);
    m_templateSearch->clear();
    refreshTemplates();
    for (int row = 0; row < m_templateList->count(); ++row) {
        const QString id = m_templateList->item(row)->data(Qt::UserRole).toString();
        if (id.startsWith(QStringLiteral("user:")) && m_templates->find(id).name == name) {
            m_templateList->setCurrentRow(row);
            break;
        }
    }
    m_status->setText(QStringLiteral("已导入模板「%1」到模板库").arg(name));
}

void TemplateStyleDialog::onNewFromTemplate() {
    const convert::TemplateRecord record = currentTemplate();
    if (record.id.isEmpty()) return;
    const auto answer = QMessageBox::question(
        this, QStringLiteral("从模板新建整篇"),
        QStringLiteral("将按「%1」的模板结构重排当前文档：\n\n"
                       "• 自动识别已有章节并匹配到模板对应位置；\n"
                       "• 正文、表格、图片与引用原样保留，未匹配章节追加到文末；\n"
                       "• 结果进入撤销栈，可随时撤销。\n\n是否继续？")
            .arg(record.name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    if (answer != QMessageBox::Yes) return;

    QString summary;
    m_resultSource = convert::TemplateLibrary::instantiateWithContent(
        m_resultSource, record, &summary);
    m_changed = true;
    m_status->setText(QStringLiteral("已按模板「%1」重排整篇：%2（点击应用并关闭提交）")
                          .arg(record.name, summary));
}

void TemplateStyleDialog::refreshStyles() {
    if (!m_styles) return;
    const QVector<convert::StyleProfile> profiles = m_styles->profiles();
    m_styleCombo->clear();
    for (const convert::StyleProfile& profile : profiles) {
        m_styleCombo->addItem(profile.name, profile.id);
    }
    if (m_styleCombo->count() > 0) m_styleCombo->setCurrentIndex(0);
}

convert::StyleProfile TemplateStyleDialog::formProfile() const {
    convert::StyleProfile profile;
    const convert::StyleProfile selected =
        m_styles ? m_styles->find(m_styleCombo->currentData().toString())
                 : convert::StyleProfile();
    profile.id = selected.id;
    profile.builtin = selected.builtin;
    profile.name = m_styleName->text().trimmed();
    profile.fontFamily = m_fontFamily->text().trimmed();
    profile.fontSizePt = m_fontSize->value();
    profile.lineSpacing = m_lineSpacing->value();
    profile.topMarginMm = m_topMargin->value();
    profile.bottomMarginMm = m_bottomMargin->value();
    profile.leftMarginMm = m_leftMargin->value();
    profile.rightMarginMm = m_rightMargin->value();
    profile.bibliographyStyle = m_bibStyle->text().trimmed();
    profile.extraPreamble = m_extraPreamble->toPlainText();
    return profile;
}

void TemplateStyleDialog::onStyleSelected() {
    if (!m_styles) return;
    const convert::StyleProfile profile =
        m_styles->find(m_styleCombo->currentData().toString());
    const QSignalBlocker b1(m_styleName), b2(m_fontFamily), b3(m_bibStyle);
    const QSignalBlocker b4(m_extraPreamble);
    m_styleName->setText(profile.name);
    m_fontFamily->setText(profile.fontFamily);
    m_fontSize->setValue(profile.fontSizePt);
    m_lineSpacing->setValue(profile.lineSpacing);
    m_topMargin->setValue(profile.topMarginMm);
    m_bottomMargin->setValue(profile.bottomMarginMm);
    m_leftMargin->setValue(profile.leftMarginMm);
    m_rightMargin->setValue(profile.rightMarginMm);
    m_bibStyle->setText(profile.bibliographyStyle);
    m_extraPreamble->setPlainText(profile.extraPreamble);
    m_stylePreview->setPlainText(convert::StyleManager::preamble(profile));
}

void TemplateStyleDialog::onApplyStyle() {
    const convert::StyleProfile profile = formProfile();
    m_resultSource = convert::StyleManager::applyToSource(m_resultSource, profile);
    m_changed = true;
    m_status->setText(QStringLiteral("已套用样式：") + profile.name
                      + QStringLiteral("（点击关闭后提交到撤销栈）"));
}

void TemplateStyleDialog::onSaveStyle() {
    if (!m_styles) return;
    convert::StyleProfile profile = formProfile();
    profile.id.clear();
    profile.builtin = false;
    profile.name = m_styleName->text().trimmed() + QStringLiteral("（副本）");
    QString error;
    if (!m_styles->saveProfile(profile, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存样式失败"), error);
        return;
    }
    refreshStyles();
    m_status->setText(QStringLiteral("已保存用户样式：") + profile.name);
}

} // namespace paper
