#include "BibliographyPanel.h"
#include "ui/Theme.h"

#include "CitationFormatter.h"
#include "CitationKeyGenerator.h"
#include "CitationMetadataCompleter.h"
#include "ZoteroConnector.h"
#include "OnlineAdapters.h"
#include "BibGroupTree.h"
#include "BibToolsDialog.h"
#include "BibEntryEditDialog.h"
#include "DuplicateDialog.h"
#include "ImportCenterDialog.h"
#include "ExportCenterDialog.h"
#include "ImportFilter.h"
#include "ReferenceExporter.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDrag>
#include <QFile>
#include <QFileDialog>
#include <QMimeData>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QSettings>
#include <QPushButton>
#include <QSplitter>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace paper {

namespace {

QString oneLine(const QString& text, int maxLen = 74) {
    QString s = text;
    s.replace(QChar('\n'), QStringLiteral(" "));
    s.replace(QChar('\r'), QString());
    s = s.simplified();
    if (s.size() > maxLen) s = s.left(maxLen - 1) + QStringLiteral("…");
    return s;
}

QString authorsLabel(const QStringList& authors) {
    if (authors.isEmpty()) return QStringLiteral("佚名");
    if (authors.size() == 1) return authors.first();
    return authors.first() + QStringLiteral(" 等");
}

QString detailRow(const QString& label, const QString& value) {
    if (value.trimmed().isEmpty()) return QString();
    const QString cell = value.startsWith(QStringLiteral("<a "))
        ? value : value.toHtmlEscaped();
    return QStringLiteral("<tr><td style='color:#64748B;padding:2px 8px 2px 0;white-space:nowrap;'>%1</td>"
                          "<td style='color:#0F172A;padding:2px 0;'>%2</td></tr>")
        .arg(label.toHtmlEscaped(), cell);
}

QString detailLinkHtml(const QString& url, const QString& text) {
    if (url.isEmpty()) return QString();
    return QStringLiteral("<a href=\"%1\">%2</a>")
        .arg(url.toHtmlEscaped(), text.toHtmlEscaped());
}

void applyEntryToRecord(PaperStudio::Bib::NormalizedRecord* record,
                        const PaperStudio::Bib::BibEntry& entry) {
    if (!record) return;
    record->title = entry.title();
    record->authors = entry.authors();
    record->year = entry.year();
    record->venue = !entry.get(QStringLiteral("journal")).isEmpty()
        ? entry.get(QStringLiteral("journal")) : entry.get(QStringLiteral("booktitle"));
    record->doi = entry.doi();
    record->url = entry.get(QStringLiteral("url"));
    record->abstractText = entry.get(QStringLiteral("abstract"));
    if (!entry.type.isEmpty()) record->type = entry.type;
}

} // namespace

BibliographyPanel::BibliographyPanel(PaperStudio::Bib::LocalLibrary* library,
                                     const QString& cachePath,
                                     QWidget* parent)
    : QWidget(parent), m_library(library), m_cachePath(cachePath) {
    setWindowTitle(QStringLiteral("文献"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("bibSearch"));
    m_searchEdit->setPlaceholderText(QStringLiteral("题名 / 作者 / DOI / 关键词，回车检索"));

    m_sourceCombo = new QComboBox(this);
    m_sourceCombo->addItem(QStringLiteral("本地库"), QStringLiteral("local"));
    m_sourceCombo->addItem(QStringLiteral("在线·聚合"), QStringLiteral("all"));
    m_sourceCombo->addItem(QStringLiteral("Crossref"), QStringLiteral("crossref"));
    m_sourceCombo->addItem(QStringLiteral("arXiv"), QStringLiteral("arxiv"));
    m_sourceCombo->addItem(QStringLiteral("OpenAlex"), QStringLiteral("openalex"));
    m_sourceCombo->addItem(QStringLiteral("PubMed"), QStringLiteral("pubmed"));

    auto* searchRow = new QHBoxLayout;
    searchRow->addWidget(m_searchEdit, 1);
    searchRow->addWidget(m_sourceCombo);
    root->addLayout(searchRow);

    m_styleCombo = new QComboBox(this);
    m_styleCombo->setObjectName(QStringLiteral("citationStyleCombo"));
    for (const auto& style : PaperStudio::Bib::CitationFormatter::styles()) {
        m_styleCombo->addItem(style.name, style.id);
        m_styleCombo->setItemData(m_styleCombo->count() - 1, style.description, Qt::ToolTipRole);
    }
    m_applyFormatButton = new QPushButton(QStringLiteral("更新引用格式"), this);
    m_applyFormatButton->setObjectName(QStringLiteral("applyCitationFormat"));
    m_applyFormatButton->setToolTip(QStringLiteral("把当前引用格式同步到全文：源码命令与可视化显示一起更新"));
    m_copyFormattedButton = new QPushButton(QStringLiteral("复制格式化引用"), this);
    m_copyFormattedButton->setObjectName(QStringLiteral("copyFormattedCitation"));
    auto* styleRow = new QHBoxLayout;
    styleRow->addWidget(new QLabel(QStringLiteral("格式"), this));
    styleRow->addWidget(m_styleCombo, 1);
    styleRow->addWidget(m_applyFormatButton);
    styleRow->addWidget(m_copyFormattedButton);
    root->addLayout(styleRow);

    connect(m_applyFormatButton, &QPushButton::clicked, this, [this]() {
        refreshListTexts();
        updateFormatPreview();
        updateDetail();
        Q_EMIT citationFormatRefreshRequested(currentStyleId());
        setStatus(QStringLiteral("已应用 %1 引用格式到全文与文献列表")
                      .arg(PaperStudio::Bib::CitationFormatter::styleName(currentStyleId())));
    });

    QSettings settings;
    const QString savedStyle = settings.value(
        QStringLiteral("citation/styleId"), QStringLiteral("gbt7714")).toString();
    const int savedIndex = m_styleCombo->findData(savedStyle);
    if (savedIndex >= 0) m_styleCombo->setCurrentIndex(savedIndex);

    auto* searchButton = new QPushButton(QStringLiteral("检索"), this);
    searchButton->setObjectName(QStringLiteral("accentButton"));
    connect(searchButton, &QPushButton::clicked, this, &BibliographyPanel::onSearch);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &BibliographyPanel::onSearch);

    auto* checkButton = new QPushButton(QStringLiteral("检查断链"), this);
    checkButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(checkButton, &QPushButton::clicked,
            this, &BibliographyPanel::healthCheckRequested);
    auto* fixButton = new QPushButton(QStringLiteral("一键修复"), this);
    fixButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(fixButton, &QPushButton::clicked,
            this, &BibliographyPanel::fixCitationsRequested);
    m_completeButton = new QPushButton(QStringLiteral("补全信息"), this);
    m_completeButton->setObjectName(QStringLiteral("completeBibMetadata"));
    m_completeButton->setToolTip(
        QStringLiteral("按 DOI / 标题匹配本地库与在线来源，补全缺失的题名、作者、年份、出处等字段"));
    connect(m_completeButton, &QPushButton::clicked,
            this, &BibliographyPanel::onCompleteMetadata);

    auto* actionRow = new QHBoxLayout;
    actionRow->addWidget(searchButton);
    actionRow->addWidget(checkButton);
    actionRow->addWidget(fixButton);
    actionRow->addWidget(m_completeButton);
    root->addLayout(actionRow);

    // v6.1.0：左侧分组树 + 右侧（结果列表 + 详情卡片）的双层 Splitter。
    auto* outerSplit = new QSplitter(Qt::Horizontal, this);
    outerSplit->setObjectName(QStringLiteral("bibGroupSplitter"));
    m_groupTree = new BibGroupTree(outerSplit);
    m_groupTree->setGroups(m_library->groups());
    m_groupTree->setSmartGroups(m_library->smartGroups());

    auto* split = new QSplitter(Qt::Vertical, outerSplit);
    split->setObjectName(QStringLiteral("bibDetailSplitter"));
    m_resultList = new QListWidget(split);
    m_resultList->setObjectName(QStringLiteral("bibResultList"));
    // EndNote 风格多选：Shift 连续 / Ctrl 非连续，支持一次插入多篇与批量操作
    m_resultList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_resultList->setDragEnabled(true);
    m_resultList->setDefaultDropAction(Qt::MoveAction);
    m_detailView = new QTextBrowser(split);
    m_detailView->setObjectName(QStringLiteral("bibDetailView"));
    m_detailView->setOpenExternalLinks(true);
    m_detailView->setStyleSheet(theme::recolor(QStringLiteral(
        "QTextBrowser{background:#FFFFFF;border:1px solid #E2E8F0;border-radius:6px;padding:6px;}")));
    split->addWidget(m_resultList);
    split->addWidget(m_detailView);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 5);
    outerSplit->addWidget(m_groupTree);
    outerSplit->addWidget(split);
    outerSplit->setStretchFactor(0, 1);
    outerSplit->setStretchFactor(1, 4);
    root->addWidget(outerSplit, 1);

    connect(m_groupTree, &BibGroupTree::groupSelected,
            this, &BibliographyPanel::onGroupSelected);
    connect(m_groupTree, &BibGroupTree::smartGroupSelected,
            this, &BibliographyPanel::onSmartGroupSelected);
    connect(m_groupTree, &BibGroupTree::manageSmartGroupsRequested,
            this, [this]() { Q_EMIT bibToolsRequested(BibToolsDialog::SmartGroups); });
    connect(m_groupTree, &BibGroupTree::entriesDropped,
            this, &BibliographyPanel::onEntriesDropped);

    auto* detailActions = new QHBoxLayout;
    m_copyBibtexButton = new QPushButton(QStringLiteral("复制 BibTeX"), this);
    m_copyBibtexButton->setObjectName(QStringLiteral("copyBibtex"));
    m_openLinkButton = new QPushButton(QStringLiteral("打开链接"), this);
    m_openLinkButton->setObjectName(QStringLiteral("openBibResource"));
    detailActions->addWidget(m_copyBibtexButton);
    detailActions->addWidget(m_openLinkButton);
    detailActions->addStretch(1);
    root->addLayout(detailActions);
    connect(m_copyBibtexButton, &QPushButton::clicked,
            this, &BibliographyPanel::onCopyBibtex);
    connect(m_openLinkButton, &QPushButton::clicked,
            this, &BibliographyPanel::onOpenLinkedResource);

    m_formatPreview = new QLabel(this);
    m_formatPreview->setObjectName(QStringLiteral("citationFormatPreview"));
    m_formatPreview->setWordWrap(true);
    m_formatPreview->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_formatPreview->setStyleSheet(theme::recolor(QStringLiteral(
        "QLabel { color:#475569; background:#F8FAFC; border:1px solid #E2E8F0; "
        "border-radius:6px; padding:6px; }")));
    root->addWidget(m_formatPreview);

    m_insertButton = new QPushButton(QStringLiteral("插入引用"), this);
    m_insertButton->setObjectName(QStringLiteral("accentButton"));
    m_addButton = new QPushButton(QStringLiteral("加入本地库"), this);
    m_addButton->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_insertButton, &QPushButton::clicked, this, &BibliographyPanel::onInsertCitation);
    connect(m_addButton, &QPushButton::clicked, this, &BibliographyPanel::onAddToLibrary);

    auto* citeRow = new QHBoxLayout;
    citeRow->addWidget(m_insertButton);
    citeRow->addWidget(m_addButton);
    root->addLayout(citeRow);

    auto* importBbt = new QPushButton(QStringLiteral("导入 BBT .bib"), this);
    auto* importZotero = new QPushButton(QStringLiteral("导入 Zotero"), this);
    importBbt->setObjectName(QStringLiteral("secondaryButton"));
    importZotero->setObjectName(QStringLiteral("secondaryButton"));
    connect(importBbt, &QPushButton::clicked, this, &BibliographyPanel::onImportBbt);
    connect(importZotero, &QPushButton::clicked, this, &BibliographyPanel::onImportZotero);
    auto* importRow = new QHBoxLayout;
    importRow->addWidget(importBbt);
    importRow->addWidget(importZotero);
    root->addLayout(importRow);

    // v6.1.0 EndNote 管理操作行
    auto* manageRow = new QHBoxLayout;
    auto* editButton = new QPushButton(QStringLiteral("编辑条目"), this);
    editButton->setObjectName(QStringLiteral("bibEditEntry"));
    editButton->setToolTip(QStringLiteral("编辑题录字段与研究笔记（EndNote Edit Reference）"));
    connect(editButton, &QPushButton::clicked, this, &BibliographyPanel::onEditEntry);
    auto* dupButton = new QPushButton(QStringLiteral("查重"), this);
    dupButton->setObjectName(QStringLiteral("bibFindDuplicates"));
    connect(dupButton, &QPushButton::clicked, this, &BibliographyPanel::onFindDuplicates);
    auto* importCenterBtn = new QPushButton(QStringLiteral("导入中心"), this);
    importCenterBtn->setObjectName(QStringLiteral("bibImportCenterButton"));
    connect(importCenterBtn, &QPushButton::clicked, this, &BibliographyPanel::onImportCenter);
    auto* exportCenterBtn = new QPushButton(QStringLiteral("导出中心"), this);
    exportCenterBtn->setObjectName(QStringLiteral("bibExportCenterButton"));
    connect(exportCenterBtn, &QPushButton::clicked, this, &BibliographyPanel::onExportCenter);
    manageRow->addWidget(editButton);
    manageRow->addWidget(dupButton);
    manageRow->addWidget(importCenterBtn);
    manageRow->addWidget(exportCenterBtn);
    root->addLayout(manageRow);

    // v6.1.5-endnote.1：文献工具行，接入高级检索 / 智能分组 / 同步校验 / 参考文献预览
    auto* toolsRow = new QHBoxLayout;
    struct ToolButton { const char* name; const char* label; int tab; QString tip; };
    const ToolButton toolButtons[] = {
        {"bibToolsAdvancedSearch", "高级检索", BibToolsDialog::AdvancedSearch,
         QStringLiteral("按分组/标签/星级/已读/年份区间/附件等组合条件筛选并排序")},
        {"bibToolsSmartGroups", "智能分组", BibToolsDialog::SmartGroups,
         QStringLiteral("创建按规则自动维护成员的智能分组")},
        {"bibToolsSyncValidate", "同步校验", BibToolsDialog::SyncValidate,
         QStringLiteral("检测并合并外部 .bib 改动，执行全库体检")},
        {"bibToolsPreview", "参考文献预览", BibToolsDialog::BibliographyPreview,
         QStringLiteral("按正文引用顺序生成参考文献列表并标出断链")}
    };
    for (const auto& tb : toolButtons) {
        auto* btn = new QPushButton(QString::fromUtf8(tb.label), this);
        btn->setObjectName(QString::fromLatin1(tb.name));
        btn->setProperty("tab", tb.tab);
        btn->setToolTip(tb.tip);
        connect(btn, &QPushButton::clicked, this, &BibliographyPanel::onBibToolsButton);
        toolsRow->addWidget(btn);
    }
    root->addLayout(toolsRow);

    // 排序行：按字段点击排序（EndNote 列头点击等价）
    auto* sortRow = new QHBoxLayout;
    sortRow->addWidget(new QLabel(QStringLiteral("排序"), this));
    struct SortButton { const char* label; const char* field; };
    const SortButton sortButtons[] = {
        {"题名", "title"}, {"作者", "author"}, {"年份", "year"}, {"期刊", "journal"}
    };
    for (const auto& sb : sortButtons) {
        auto* btn = new QPushButton(QString::fromUtf8(sb.label), this);
        btn->setObjectName(QStringLiteral("bibSort_") + QString::fromUtf8(sb.field));
        btn->setProperty("sortField", QString::fromUtf8(sb.field));
        connect(btn, &QPushButton::clicked, this, &BibliographyPanel::onSortByColumn);
        sortRow->addWidget(btn);
    }
    auto* copyCiteBtn = new QPushButton(QStringLiteral("复制引用键"), this);
    copyCiteBtn->setObjectName(QStringLiteral("bibCopyCiteKeys"));
    copyCiteBtn->setToolTip(QStringLiteral("复制选中条目的 \\cite{key1,key2}，可粘贴到 Word 或源码"));
    connect(copyCiteBtn, &QPushButton::clicked, this, &BibliographyPanel::onCopyCiteKeys);
    sortRow->addWidget(copyCiteBtn);
    root->addLayout(sortRow);

    m_statusLabel = new QLabel(QStringLiteral("本地库：%1 条").arg(m_library->all().size()), this);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setObjectName(QStringLiteral("bibStatusLabel"));
    root->addWidget(m_statusLabel);

    m_healthLabel = new QLabel(this);
    m_healthLabel->setWordWrap(true);
    m_healthLabel->setObjectName(QStringLiteral("bibHealthHint"));
    root->addWidget(m_healthLabel);

    connect(m_resultList, &QListWidget::currentRowChanged,
            this, &BibliographyPanel::updateButtons);
    connect(m_resultList, &QListWidget::currentRowChanged,
            this, &BibliographyPanel::updateFormatPreview);
    connect(m_resultList, &QListWidget::currentRowChanged,
            this, &BibliographyPanel::updateDetail);
    connect(m_styleCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BibliographyPanel::onStyleChanged);
    connect(m_copyFormattedButton, &QPushButton::clicked,
            this, &BibliographyPanel::onCopyFormatted);
    connect(m_resultList, &QListWidget::itemDoubleClicked,
            this, &BibliographyPanel::onInsertCitation);

    setEnabledSources({QStringLiteral("crossref"), QStringLiteral("arxiv"),
                       QStringLiteral("openalex"), QStringLiteral("pubmed")});
    updateButtons();
    updateFormatPreview();
    updateDetail();
}

BibliographyPanel::~BibliographyPanel() {
    if (m_metadataWatcher) {
        m_metadataWatcher->cancel();
        m_metadataWatcher->waitForFinished();
        delete m_metadataWatcher;
    }
    if (m_searchWatcher) {
        m_searchWatcher->cancel();
        m_searchWatcher->waitForFinished();
        delete m_searchWatcher;
    }
}

void BibliographyPanel::setStatus(const QString& text) {
    m_statusLabel->setText(text);
}

void BibliographyPanel::setHealthHint(const QString& text) {
    if (!m_healthLabel) return;
    m_healthLabel->setText(text);
    m_healthLabel->setVisible(!text.isEmpty());
}

void BibliographyPanel::setEnabledSources(const QStringList& sources) {
    m_enabledSources = sources;
    const QString previous = m_sourceCombo ? m_sourceCombo->currentData().toString() : QString();
    m_sourceCombo->clear();
    m_sourceCombo->addItem(QStringLiteral("本地库"), QStringLiteral("local"));
    if (!m_enabledSources.isEmpty()) {
        m_sourceCombo->addItem(QStringLiteral("在线·聚合"), QStringLiteral("all"));
        struct Label { const char* key; const char* text; };
        const Label labels[] = {
            {"crossref", "Crossref"}, {"arxiv", "arXiv"},
            {"openalex", "OpenAlex"}, {"pubmed", "PubMed"},
        };
        for (const Label& label : labels) {
            if (m_enabledSources.contains(QString::fromUtf8(label.key))) {
                m_sourceCombo->addItem(QString::fromUtf8(label.text),
                                       QString::fromUtf8(label.key));
            }
        }
    }
    const int index = m_sourceCombo->findData(previous);
    m_sourceCombo->setCurrentIndex(index >= 0 ? index : 0);
}

void BibliographyPanel::setCacheTtlHours(int hours) {
    m_cacheTtlHours = qMax(0, hours);
}

void BibliographyPanel::fillItems(const QVector<ItemData>& items, const QString& summary) {
    m_items = items;
    refreshListTexts();
    setStatus(summary);
    updateButtons();
    updateDetail();
}

void BibliographyPanel::refreshListTexts() {
    if (!m_resultList) return;
    const int selected = m_resultList->currentRow();
    m_resultList->clear();
    for (int i = 0; i < m_items.size(); ++i) {
        const ItemData& item = m_items.at(i);
        QString error;
        const PaperStudio::Bib::BibEntry entry = entryFromItem(item, &error);
        if (!error.isEmpty()) {
            m_resultList->addItem(error);
            continue;
        }
        const QString formatted = PaperStudio::Bib::CitationFormatter::format(
            entry, currentStyleId(), i + 1);
        QString prefix = item.kind == ItemKind::Local
            ? QStringLiteral("[本地 %1] ").arg(item.key)
            : QStringLiteral("[%1·在线] ").arg(item.record.source);
        // EndNote 风格状态列：已读黑点、星级、附件回形针
        if (item.kind == ItemKind::Local) {
            if (const auto* e = m_library->get(item.key)) {
                if (!e->read) prefix += QStringLiteral("● ");
                if (e->rating > 0) prefix += QString(e->rating, QChar(0x2605)) + QStringLiteral(" ");
                if (!e->attachments.isEmpty() || !e->pdfPath.isEmpty()) {
                    prefix += QStringLiteral("📎 ");
                }
            }
        }
        auto* listItem = new QListWidgetItem(prefix + oneLine(formatted, 118));
        if (item.kind == ItemKind::Local && !item.key.isEmpty()) {
            listItem->setData(Qt::UserRole, item.key);  // 供拖拽与详情使用
        }
        m_resultList->addItem(listItem);
    }
    if (selected >= 0 && selected < m_resultList->count()) {
        m_resultList->setCurrentRow(selected);
    }
    updateFormatPreview();
}

void BibliographyPanel::refreshLocal() {
    m_sourceCombo->setCurrentIndex(m_sourceCombo->findData(QStringLiteral("local")));
    m_searchEdit->clear();
    QVector<ItemData> items;
    if (!m_activeSmartGroupId.isEmpty()) {
        const auto group = m_library->smartGroups().find(m_activeSmartGroupId);
        const QStringList memberKeys = m_library->smartGroups().keysOf(
            m_activeSmartGroupId, m_library->allIncludingTrashed());
        for (const PaperStudio::Bib::BibEntry& e : m_library->all()) {
            if (!memberKeys.contains(e.key)) continue;
            ItemData d;
            d.kind = ItemKind::Local;
            d.key = e.key;
            items << d;
        }
        fillItems(items, QStringLiteral("智能分组「%1」：%2 条（按规则实时计算）")
                             .arg(group.name.isEmpty() ? m_activeSmartGroupId : group.name)
                             .arg(items.size()));
        return;
    }
    const bool byGroup = !m_activeGroupId.isEmpty()
        && m_activeGroupId != QStringLiteral("__all__")
        && m_activeGroupId != QStringLiteral("__trash__");
    for (const PaperStudio::Bib::BibEntry& e : m_library->all()) {
        if (byGroup && e.groupId != m_activeGroupId) continue;
        ItemData d;
        d.kind = ItemKind::Local;
        d.key = e.key;
        items << d;
    }
    if (byGroup) {
        const QString name = m_library->groups().find(m_activeGroupId).name;
        fillItems(items, QStringLiteral("分组「%1」：%2 条").arg(name).arg(items.size()));
    } else {
        fillItems(items, QStringLiteral("本地库：%1 条").arg(items.size()));
    }
}

void BibliographyPanel::updateButtons() {
    const bool hasSelection = m_resultList && m_resultList->currentRow() >= 0;
    m_insertButton->setEnabled(hasSelection);
    m_addButton->setEnabled(hasSelection);
    if (m_completeButton) m_completeButton->setEnabled(hasSelection && !m_metadataWatcher);
    if (m_copyBibtexButton) m_copyBibtexButton->setEnabled(hasSelection);
    if (m_openLinkButton) {
        const QString link = detailLink();
        m_openLinkButton->setEnabled(!link.isEmpty());
        m_openLinkButton->setText(link.startsWith(QStringLiteral("file:"))
            ? QStringLiteral("打开 PDF") : QStringLiteral("打开链接"));
    }
}

QString BibliographyPanel::currentStyleId() const {
    return m_styleCombo ? m_styleCombo->currentData().toString()
                        : QStringLiteral("gbt7714");
}

void BibliographyPanel::updateFormatPreview() {
    if (!m_formatPreview) return;
    const QString id = currentStyleId();
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    const QString text = ok ? PaperStudio::Bib::CitationFormatter::format(
                                  entry, id, m_resultList->currentRow() + 1)
                            : PaperStudio::Bib::CitationFormatter::sample(id);
    m_formatPreview->setText(
        QStringLiteral("%1\n%2")
            .arg(PaperStudio::Bib::CitationFormatter::styleName(id), text));
    if (m_copyFormattedButton) {
        m_copyFormattedButton->setEnabled(ok);
        m_copyFormattedButton->setToolTip(
            ok ? QStringLiteral("复制当前条目在该格式下的参考文献文本")
               : QStringLiteral("请先选择一条文献"));
    }
}

QString BibliographyPanel::detailLink() const {
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    if (!ok) return QString();
    if (!entry.pdfPath.isEmpty() && QFileInfo::exists(entry.pdfPath)) {
        return QUrl::fromLocalFile(entry.pdfPath).toString();
    }
    const QString doi = entry.doi();
    if (!doi.isEmpty()) return QStringLiteral("https://doi.org/") + doi;
    const QString url = entry.get(QStringLiteral("url"));
    return url;
}

void BibliographyPanel::updateDetail() {
    if (!m_detailView) return;
    const int row = m_resultList ? m_resultList->currentRow() : -1;
    if (row < 0) {
        m_detailView->setText(QStringLiteral(
            "<div style='color:#64748B;font-size:11px;'>"
            "单击上方任意一条文献，在此查看题名、作者、出处、摘要、DOI 等详细信息。"
            "双击条目可直接插入引用。</div>"));
        updateButtons();
        return;
    }

    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    if (!ok) {
        m_detailView->setText(error.toHtmlEscaped());
        updateButtons();
        return;
    }

    const QString title = entry.title().isEmpty()
        ? QStringLiteral("（无题名）") : entry.title();
    const QString authors = entry.authors().join(QStringLiteral("、"));
    const QString journal = entry.get(QStringLiteral("journal"));
    const QString booktitle = entry.get(QStringLiteral("booktitle"));
    const QString source = !journal.isEmpty() ? journal : booktitle;
    QString volume = entry.get(QStringLiteral("volume"));
    const QString number = entry.get(QStringLiteral("number"));
    if (!number.isEmpty()) volume += QStringLiteral("(") + number + QStringLiteral(")");
    const QString pages = entry.get(QStringLiteral("pages"));
    const QString abstract = entry.get(QStringLiteral("abstract"));

    QString rows;
    rows += detailRow(QStringLiteral("作者"), authors);
    rows += detailRow(QStringLiteral("年份"), entry.year());
    rows += detailRow(QStringLiteral("类型"), entry.type);
    rows += detailRow(QStringLiteral("出处"), source);
    rows += detailRow(QStringLiteral("卷期"), volume);
    rows += detailRow(QStringLiteral("页码"), pages);
    rows += detailRow(QStringLiteral("出版社"), entry.get(QStringLiteral("publisher")));
    rows += detailRow(QStringLiteral("引用键"), entry.key);
    const QString doi = entry.doi();
    if (!doi.isEmpty()) {
        rows += detailRow(QStringLiteral("DOI"),
                          detailLinkHtml(QStringLiteral("https://doi.org/") + doi, doi));
    }
    const QString url = entry.get(QStringLiteral("url"));
    if (!url.isEmpty()) rows += detailRow(QStringLiteral("链接"), detailLinkHtml(url, url));
    rows += detailRow(QStringLiteral("关键词"), entry.get(QStringLiteral("keywords")));
    rows += detailRow(QStringLiteral("标签"), entry.tags.join(QStringLiteral("、")));
    rows += detailRow(QStringLiteral("PDF"), entry.pdfPath);
    for (auto it = entry.extra.constBegin(); it != entry.extra.constEnd(); ++it) {
        rows += detailRow(it.key(), it.value());
    }

    const QString formatted = PaperStudio::Bib::CitationFormatter::format(
        entry, currentStyleId(), row + 1);
    QString html = QStringLiteral(
        "<div style='font-size:11px;line-height:1.5;'>"
        "<div style='font-size:13px;font-weight:700;color:#0F172A;margin-bottom:4px;'>%1</div>"
        "<table style='width:100%;border-collapse:collapse;'>%2</table>")
        .arg(title.toHtmlEscaped(), rows);
    if (!abstract.isEmpty()) {
        html += QStringLiteral("<div style='margin-top:6px;color:#475569;'><b>摘要</b><br>%1</div>")
            .arg(abstract.toHtmlEscaped());
    }
    html += QStringLiteral("<div style='margin-top:6px;padding:5px;background:#F8FAFC;"
                           "border-radius:4px;color:#334155;'><b>%3</b><br>%4</div>")
        .arg(PaperStudio::Bib::CitationFormatter::styleName(currentStyleId()).toHtmlEscaped(),
             formatted.toHtmlEscaped());
    html += QStringLiteral("<pre style='margin-top:6px;font-size:9px;color:#64748B;"
                           "white-space:pre-wrap;'>%5</pre></div>")
        .arg(entry.toBib().toHtmlEscaped());
    m_detailView->setHtml(html);
    updateButtons();
}

void BibliographyPanel::onCopyBibtex() {
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    if (!ok) {
        setStatus(error.isEmpty() ? QStringLiteral("请先选择一条文献") : error);
        return;
    }
    QApplication::clipboard()->setText(entry.toBib());
    setStatus(QStringLiteral("已复制 BibTeX：") + entry.key);
}

void BibliographyPanel::onOpenLinkedResource() {
    const QString link = detailLink();
    if (link.isEmpty()) {
        setStatus(QStringLiteral("该条目没有可打开的 PDF 或链接"));
        return;
    }
    QDesktopServices::openUrl(QUrl(link));
    setStatus(QStringLiteral("已打开关联资源"));
}

void BibliographyPanel::onStyleChanged() {
    QSettings settings;
    settings.setValue(QStringLiteral("citation/styleId"), currentStyleId());
    refreshListTexts();
    updateDetail();
}

void BibliographyPanel::onCompleteMetadata() {
    if (m_metadataWatcher) {
        setStatus(QStringLiteral("文献信息补全仍在进行…"));
        return;
    }
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    if (!ok) {
        setStatus(error.isEmpty() ? QStringLiteral("请先选择一条文献") : error);
        return;
    }
    const QString query = !entry.doi().isEmpty() ? entry.doi() : entry.title();
    if (query.trimmed().isEmpty()) {
        setStatus(QStringLiteral("该条目缺少题名和 DOI，无法自动补全"));
        return;
    }
    m_metadataTargetKey = entry.key;
    m_metadataTargetRow = m_resultList ? m_resultList->currentRow() : -1;

    auto* watcher = new QFutureWatcher<MetadataOutcome>(this);
    m_metadataWatcher = watcher;
    connect(watcher, &QFutureWatcher<MetadataOutcome>::finished,
            this, &BibliographyPanel::onMetadataFinished);
    const QStringList sources = m_enabledSources;
    const QString cachePath = m_cachePath;
    const int ttlHours = m_cacheTtlHours;
    setStatus(QStringLiteral("正在补全文献信息：") + oneLine(query, 30));
    watcher->setFuture(QtConcurrent::run([query, sources, cachePath, ttlHours]() {
        MetadataOutcome outcome;
        if (sources.isEmpty()) return outcome;
        QList<PaperStudio::Bib::SearchAdapter*> adapters;
        for (const QString& source : sources) {
            if (source == QStringLiteral("crossref")) adapters << new PaperStudio::Bib::CrossrefAdapter;
            else if (source == QStringLiteral("arxiv")) adapters << new PaperStudio::Bib::ArxivAdapter;
            else if (source == QStringLiteral("openalex")) adapters << new PaperStudio::Bib::OpenAlexAdapter;
            else if (source == QStringLiteral("pubmed")) adapters << new PaperStudio::Bib::PubmedAdapter;
        }
        PaperStudio::Bib::AggregatedSearch aggregated(adapters, cachePath, ttlHours * 3600, 3);
        try {
            outcome.records = aggregated.search(query, sources).records;
        } catch (const QString& err) {
            outcome.fatal = err;
        } catch (...) {
            outcome.fatal = QStringLiteral("未知检索错误");
        }
        qDeleteAll(adapters);
        return outcome;
    }));
    updateButtons();
}

void BibliographyPanel::onMetadataFinished() {
    auto* watcher = static_cast<QFutureWatcher<MetadataOutcome>*>(sender());
    if (!watcher) return;
    const MetadataOutcome outcome = watcher->result();
    watcher->deleteLater();
    if (m_metadataWatcher == watcher) m_metadataWatcher = nullptr;

    const int row = m_metadataTargetRow;
    if (row < 0 || row >= m_items.size()) {
        setStatus(QStringLiteral("补全目标已变化，请重新选择条目"));
        updateButtons();
        return;
    }
    const ItemData item = m_items.at(row);
    QList<PaperStudio::Bib::BibEntry> localEntries =
        m_library ? m_library->all() : QList<PaperStudio::Bib::BibEntry>();

    int filled = 0;
    if (item.kind == ItemKind::Local && m_library) {
        PaperStudio::Bib::BibEntry* stored = m_library->get(m_metadataTargetKey);
        if (!stored) {
            setStatus(QStringLiteral("该条目已从本地库移除，请刷新"));
            updateButtons();
            return;
        }
        const PaperStudio::Bib::BibEntry completed =
            PaperStudio::Bib::CitationMetadataCompleter::complete(
                *stored, localEntries, outcome.records, &filled);
        if (filled > 0) {
            stored->fields = completed.fields;
            m_library->save();
            emit libraryChanged();
            refreshLocal();
            for (int i = 0; i < m_items.size(); ++i) {
                if (m_items.at(i).key == m_metadataTargetKey) {
                    m_resultList->setCurrentRow(i);
                    break;
                }
            }
        }
    } else {
        QString error;
        const PaperStudio::Bib::BibEntry current = entryFromItem(item, &error);
        const PaperStudio::Bib::BibEntry completed =
            PaperStudio::Bib::CitationMetadataCompleter::complete(
                current, localEntries, outcome.records, &filled);
        if (filled > 0) {
            applyEntryToRecord(&m_items[row].record, completed);
            refreshListTexts();
            updateDetail();
        }
    }

    QString status = filled > 0
        ? QStringLiteral("已为「%1」补全 %2 个字段，列表与引用格式已同步")
              .arg(m_metadataTargetKey, QString::number(filled))
        : QStringLiteral("未发现可补全字段；可先在线检索同名文献后重试");
    if (!outcome.fatal.isEmpty()) status += QStringLiteral("；在线补全失败：") + outcome.fatal;
    setStatus(status);
    updateButtons();
}

void BibliographyPanel::onCopyFormatted() {
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry entry = entryForCurrentItem(&ok, &error);
    if (!ok) {
        setStatus(error.isEmpty() ? QStringLiteral("请先选择一条文献") : error);
        return;
    }
    const QString text = PaperStudio::Bib::CitationFormatter::format(
        entry, currentStyleId(), m_resultList->currentRow() + 1);
    QApplication::clipboard()->setText(text);
    setStatus(QStringLiteral("已复制 %1 格式引用")
                  .arg(PaperStudio::Bib::CitationFormatter::styleName(currentStyleId())));
}

void BibliographyPanel::onSearch() {
    const QString query = m_searchEdit->text().trimmed();
    const QString source = m_sourceCombo->currentData().toString();

    if (source == QStringLiteral("local")) {
        QVector<ItemData> items;
        for (const PaperStudio::Bib::BibEntry& e : m_library->search(query, 40)) {
            ItemData d;
            d.kind = ItemKind::Local;
            d.key = e.key;
            items << d;
        }
        fillItems(items, QStringLiteral("本地命中 %1 条").arg(items.size()));
        return;
    }

    if (query.isEmpty()) {
        setStatus(QStringLiteral("请输入检索关键词"));
        return;
    }
    if (m_searchWatcher) {
        setStatus(QStringLiteral("上一次检索仍在进行…"));
        return;
    }

    QStringList sources = m_enabledSources;
    if (source != QStringLiteral("all")) {
        if (!sources.contains(source)) {
            setStatus(QStringLiteral("该数据源已在设置中禁用，请到「编辑 → 设置」开启"));
            return;
        }
        sources = {source};
    }
    if (sources.isEmpty()) {
        setStatus(QStringLiteral("设置中未启用任何在线数据源"));
        return;
    }

    auto* watcher = new QFutureWatcher<SearchOutcome>(this);
    m_searchWatcher = watcher;
    connect(watcher, &QFutureWatcher<SearchOutcome>::finished,
            this, &BibliographyPanel::onSearchFinished);
    setStatus(QStringLiteral("在线检索中：") + query);

    watcher->setFuture(QtConcurrent::run([query, sources, cachePath = m_cachePath,
                                          ttlHours = m_cacheTtlHours]() {
        SearchOutcome outcome;
        QList<PaperStudio::Bib::SearchAdapter*> adapters;
        for (const QString& name : sources) {
            if (name == QStringLiteral("crossref")) {
                adapters << new PaperStudio::Bib::CrossrefAdapter;
            } else if (name == QStringLiteral("arxiv")) {
                adapters << new PaperStudio::Bib::ArxivAdapter;
            } else if (name == QStringLiteral("openalex")) {
                adapters << new PaperStudio::Bib::OpenAlexAdapter;
            } else if (name == QStringLiteral("pubmed")) {
                adapters << new PaperStudio::Bib::PubmedAdapter;
            }
        }
        PaperStudio::Bib::AggregatedSearch aggregated(adapters, cachePath, ttlHours * 3600, 5);
        try {
            const PaperStudio::Bib::AggregatedResult result = aggregated.search(query, sources);
            outcome.records = result.records;
            outcome.errors = result.errors;
        } catch (const QString& err) {
            outcome.fatal = err;
        } catch (...) {
            outcome.fatal = QStringLiteral("未知检索错误");
        }
        qDeleteAll(adapters);
        return outcome;
    }));
}

void BibliographyPanel::onSearchFinished() {
    auto* watcher = static_cast<QFutureWatcher<SearchOutcome>*>(sender());
    if (!watcher) return;
    const SearchOutcome outcome = watcher->result();
    watcher->deleteLater();
    if (m_searchWatcher == watcher) m_searchWatcher = nullptr;

    QVector<ItemData> items;
    for (const PaperStudio::Bib::NormalizedRecord& record : outcome.records) {
        ItemData d;
        d.kind = ItemKind::Online;
        d.record = record;
        items << d;
    }
    QString summary = QStringLiteral("在线命中 %1 条").arg(items.size());
    if (!outcome.fatal.isEmpty()) summary += QStringLiteral("；失败：") + outcome.fatal;
    for (auto it = outcome.errors.constBegin(); it != outcome.errors.constEnd(); ++it) {
        summary += QStringLiteral("；%1 不可用：%2").arg(it.key(), oneLine(it.value(), 30));
    }
    fillItems(items, summary);
}

PaperStudio::Bib::BibEntry BibliographyPanel::entryFromItem(const ItemData& item,
                                                            QString* error) const {
    if (item.kind == ItemKind::Local) {
        const PaperStudio::Bib::BibEntry* e = m_library ? m_library->get(item.key) : nullptr;
        if (!e) {
            if (error) *error = QStringLiteral("条目已从本地库移除，请刷新");
            return {};
        }
        return *e;
    }

    PaperStudio::Bib::BibEntry e = item.record.toBibEntry(QStringLiteral("pending"));
    const QString generated = PaperStudio::Bib::CitationKeyGenerator().render(e);
    const QString key = generated.isEmpty() ? QStringLiteral("ref") + item.record.year
                                            : generated;
    e.key = key;
    e.fields.insert(QStringLiteral("key"), key);
    return e;
}

PaperStudio::Bib::BibEntry BibliographyPanel::entryForCurrentItem(bool* ok, QString* error) const {
    const int row = m_resultList ? m_resultList->currentRow() : -1;
    if (row < 0 || row >= m_items.size()) {
        if (ok) *ok = false;
        if (error) *error = QStringLiteral("请先选择一条文献");
        return {};
    }
    PaperStudio::Bib::BibEntry entry = entryFromItem(m_items.at(row), error);
    const bool found = error == nullptr || error->isEmpty();
    if (ok) *ok = found;
    if (!found && error && error->isEmpty()) {
        *error = QStringLiteral("条目已从本地库移除，请刷新");
    }
    return entry;
}

QString BibliographyPanel::addCurrentToLibrary(bool* ok, QString* error) {
    bool localOk = false;
    const PaperStudio::Bib::BibEntry e = entryForCurrentItem(&localOk, error);
    if (!localOk) {
        if (ok) *ok = false;
        return {};
    }
    const PaperStudio::Bib::AddOutcome outcome = m_library->add(e);
    if (outcome.action != QStringLiteral("duplicate")) m_library->save();
    emit libraryChanged();
    if (ok) *ok = true;
    return outcome.entry.key;
}

void BibliographyPanel::onInsertCitation() {
    bool ok = false;
    QString error;
    const QString key = addCurrentToLibrary(&ok, &error);
    if (!ok) {
        setStatus(error);
        return;
    }
    setStatus(QStringLiteral("已插入引用：\\cite{%1}").arg(key));
    emit citationKeysRequested({key});
}

void BibliographyPanel::onAddToLibrary() {
    bool ok = false;
    QString error;
    const QString key = addCurrentToLibrary(&ok, &error);
    if (!ok) {
        setStatus(error);
        return;
    }
    setStatus(QStringLiteral("已保存到本地库：") + key);
    refreshLocal();
}

void BibliographyPanel::onImportBbt() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入 Better BibTeX 导出的 .bib"), QString(),
        QStringLiteral("BibTeX (*.bib);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    const QList<PaperStudio::Bib::BibEntry> entries =
        PaperStudio::Bib::importBbtBib(path, &error);
    if (!error.isEmpty()) {
        setStatus(QStringLiteral("导入失败：") + error);
        return;
    }
    int added = 0, merged = 0;
    for (const PaperStudio::Bib::BibEntry& e : entries) {
        const PaperStudio::Bib::AddOutcome outcome = m_library->add(e);
        if (outcome.action == QStringLiteral("added")) ++added;
        if (outcome.action == QStringLiteral("merged")) ++merged;
    }
    m_library->save();
    refreshLocal();
    emit libraryChanged();
    setStatus(QStringLiteral("BBT 导入 %1 条：新增 %2，合并 %3")
                  .arg(entries.size()).arg(added).arg(merged));
}

void BibliographyPanel::onImportZotero() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("只读导入 Zotero 数据库"), QString(),
        QStringLiteral("Zotero SQLite (*.sqlite *.db);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    const QList<PaperStudio::Bib::BibEntry> entries =
        PaperStudio::Bib::importZoteroSqlite(path, &error);
    if (!error.isEmpty()) {
        setStatus(QStringLiteral("导入失败：") + error);
        return;
    }
    int added = 0, merged = 0;
    for (const PaperStudio::Bib::BibEntry& e : entries) {
        const PaperStudio::Bib::AddOutcome outcome = m_library->add(e);
        if (outcome.action == QStringLiteral("added")) ++added;
        if (outcome.action == QStringLiteral("merged")) ++merged;
    }
    m_library->save();
    refreshLocal();
    emit libraryChanged();
    setStatus(QStringLiteral("Zotero 只读导入 %1 条：新增 %2，合并 %3")
                  .arg(entries.size()).arg(added).arg(merged));
}

// ---------------- v6.1.0 EndNote 风格管理操作 ----------------

void BibliographyPanel::onEditEntry() {
    bool ok = false;
    QString error;
    const PaperStudio::Bib::BibEntry current = entryForCurrentItem(&ok, &error);
    if (!ok || current.key.isEmpty()) {
        setStatus(QStringLiteral("请先选择一条本地文献再编辑"));
        return;
    }
    BibEntryEditDialog dialog(current, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const PaperStudio::Bib::BibEntry updated = dialog.entry();
    if (!m_library->update(current.key, updated)) {
        setStatus(QStringLiteral("编辑失败：文献已不存在"));
        return;
    }
    m_library->save();
    Q_EMIT libraryChanged();
    refreshLocal();
    setStatus(QStringLiteral("已保存「%1」的修改与研究笔记").arg(current.key));
}

void BibliographyPanel::onFindDuplicates() {
    const QList<PaperStudio::Bib::BibEntry> entries = m_library->all();
    DuplicateDialog dialog(entries, this);
    dialog.exec();
    const auto resolutions = dialog.resolutions();
    if (resolutions.isEmpty()) return;
    int merged = 0, trashed = 0;
    for (const auto& r : resolutions) {
        if (r.action == DuplicateResolution::TrashSecond) {
            if (m_library->remove(r.duplicateKey, true)) ++trashed;
        } else if (r.action == DuplicateResolution::Merge) {
            const auto* primary = m_library->get(r.preferredKey);
            const auto* duplicate = m_library->get(r.duplicateKey);
            if (!primary || !duplicate) continue;
            PaperStudio::Bib::BibEntry mergedEntry = *primary;
            for (auto it = duplicate->fields.constBegin(); it != duplicate->fields.constEnd(); ++it) {
                if (mergedEntry.get(it.key()).isEmpty() && !it.value().isEmpty()) {
                    mergedEntry.fields.insert(it.key(), it.value());
                }
            }
            m_library->update(r.preferredKey, mergedEntry);
            m_library->remove(r.duplicateKey, true);
            ++merged;
        }
    }
    if (merged + trashed > 0) {
        m_library->save();
        Q_EMIT libraryChanged();
        refreshLocal();
        setStatus(QStringLiteral("查重处理：合并 %1 条，移入回收站 %2 条").arg(merged).arg(trashed));
    }
}

void BibliographyPanel::onImportCenter() {
    ImportCenterDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString path = dialog.filePath();
    if (path.isEmpty()) return;
    const auto result = PaperStudio::Bib::ImportFilterRegistry::instance()
                            .import(path, dialog.filterId());
    int added = 0, merged = 0;
    for (const auto& e : result.entries) {
        const auto outcome = m_library->add(e);
        if (outcome.action == QStringLiteral("added")) ++added;
        if (outcome.action == QStringLiteral("merged")) ++merged;
    }
    if (added + merged > 0) {
        m_library->save();
        Q_EMIT libraryChanged();
    }
    refreshLocal();
    if (!result.issues.isEmpty()) {
        setStatus(QStringLiteral("导入完成：新增 %1，合并 %2；提示 %3")
                      .arg(added).arg(merged).arg(result.issues.first()));
    } else {
        setStatus(QStringLiteral("导入完成：新增 %1，合并 %2").arg(added).arg(merged));
    }
}

void BibliographyPanel::onExportCenter() {
    QList<PaperStudio::Bib::BibEntry> entries;
    const QList<QListWidgetItem*> selected = m_resultList ? m_resultList->selectedItems() : QList<QListWidgetItem*>();
    if (!selected.isEmpty()) {
        for (QListWidgetItem* item : selected) {
            const int row = m_resultList->row(item);
            if (row < 0 || row >= m_items.size()) continue;
            if (m_items.at(row).kind == ItemKind::Local) {
                if (const auto* e = m_library->get(m_items.at(row).key)) entries << *e;
            }
        }
    }
    if (entries.isEmpty()) entries = m_library->all();

    ExportCenterDialog dialog(entries, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const QString path = dialog.filePath();
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        setStatus(QStringLiteral("导出失败：无法写入 ") + path);
        return;
    }
    file.write(PaperStudio::Bib::ReferenceExporter::exportText(entries, dialog.format()).toUtf8());
    file.close();
    setStatus(QStringLiteral("已导出 %1 条到 %2").arg(entries.size()).arg(path));
}

void BibliographyPanel::onGroupSelected(const QString& groupId) {
    m_activeGroupId = groupId;
    m_activeSmartGroupId.clear();
    if (groupId == QStringLiteral("__trash__")) {
        fillItems({}, QStringLiteral("回收站：%1 条（使用编辑操作可恢复）")
                       .arg(m_library->trashedEntries().size()));
        return;
    }
    refreshLocal();
}

void BibliographyPanel::onSmartGroupSelected(const QString& id) {
    m_activeGroupId.clear();
    m_activeSmartGroupId = id;
    refreshLocal();
}

void BibliographyPanel::onBibToolsButton() {
    auto* button = qobject_cast<QPushButton*>(sender());
    if (!button) return;
    Q_EMIT bibToolsRequested(button->property("tab").toInt());
}

void BibliographyPanel::showQueryResult(const QStringList& keys, const QString& summary) {
    m_activeGroupId.clear();
    m_activeSmartGroupId.clear();
    QVector<ItemData> items;
    for (const QString& key : keys) {
        if (!m_library->get(key)) continue;
        ItemData d;
        d.kind = ItemKind::Local;
        d.key = key;
        items << d;
    }
    fillItems(items, summary);
}

void BibliographyPanel::refreshSmartGroups() {
    if (m_groupTree) m_groupTree->setSmartGroups(m_library->smartGroups());
    if (!m_activeSmartGroupId.isEmpty()
        && !m_library->smartGroups().contains(m_activeSmartGroupId)) {
        m_activeSmartGroupId.clear();
        refreshLocal();
    }
}

void BibliographyPanel::onEntriesDropped(const QStringList& keys, const QString& groupId) {
    int changed = 0;
    for (const QString& key : keys) {
        if (m_library->setGroup(key, groupId)) ++changed;
    }
    if (changed > 0) {
        m_library->save();
        Q_EMIT libraryChanged();
        refreshLocal();
        setStatus(QStringLiteral("已将 %1 条文献移动到分组").arg(changed));
    }
}

void BibliographyPanel::onSortByColumn() {
    auto* button = qobject_cast<QPushButton*>(sender());
    if (!button) return;
    const QString field = button->property("sortField").toString();
    if (field.isEmpty()) return;
    m_sortOrder = (m_sortField == field && m_sortOrder == Qt::AscendingOrder)
                      ? Qt::DescendingOrder : Qt::AscendingOrder;
    m_sortField = field;

    std::stable_sort(m_items.begin(), m_items.end(),
        [this](const ItemData& a, const ItemData& b) {
            QString va, vb;
            const auto* ea = m_library->get(a.key);
            const auto* eb = m_library->get(b.key);
            va = ea ? ea->get(m_sortField) : a.record.title;
            vb = eb ? eb->get(m_sortField) : b.record.title;
            if (m_sortField == QStringLiteral("author")) {
                va = ea ? ea->authors().value(0) : a.record.authors.value(0);
                vb = eb ? eb->authors().value(0) : b.record.authors.value(0);
            }
            return m_sortOrder == Qt::AscendingOrder ? va < vb : va > vb;
        });
    refreshListTexts();
    setStatus(QStringLiteral("已按 %1 %2 排序")
                  .arg(field, m_sortOrder == Qt::AscendingOrder
                                  ? QStringLiteral("升序") : QStringLiteral("降序")));
}

QStringList BibliographyPanel::selectedKeys() const {
    QStringList keys;
    const QList<QListWidgetItem*> selected = m_resultList ? m_resultList->selectedItems()
                                                         : QList<QListWidgetItem*>();
    for (QListWidgetItem* item : selected) {
        const int row = m_resultList->row(item);
        if (row >= 0 && row < m_items.size() && !m_items.at(row).key.isEmpty()) {
            keys << m_items.at(row).key;
        }
    }
    return keys;
}

void BibliographyPanel::onCopyCiteKeys() {
    QStringList keys = selectedKeys();
    if (keys.isEmpty()) {
        setStatus(QStringLiteral("请先选择要复制引用键的文献"));
        return;
    }
    const QString cite = QStringLiteral("\\cite{%1}").arg(keys.join(','));
    QApplication::clipboard()->setText(cite);
    setStatus(QStringLiteral("已复制 %1：%2").arg(cite));
}

} // namespace paper
