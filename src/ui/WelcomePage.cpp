#include "WelcomePage.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

namespace paper {

namespace {

constexpr int kContentMaxWidth = 920;

} // namespace

WelcomePage::WelcomePage(bool showOnStartup, QWidget* parent)
    : QWidget(parent) {
    setObjectName(QStringLiteral("welcomePage"));
    setAttribute(Qt::WA_StyledBackground, true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("welcomeScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);

    auto* canvas = new QWidget(scroll);
    canvas->setObjectName(QStringLiteral("welcomeCanvas"));
    auto* canvasLayout = new QHBoxLayout(canvas);
    canvasLayout->setContentsMargins(32, 28, 32, 28);
    canvasLayout->addStretch(0);

    auto* content = new QWidget(canvas);
    content->setObjectName(QStringLiteral("welcomeContent"));
    content->setMaximumWidth(kContentMaxWidth);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);
    canvasLayout->addWidget(content, 1);
    canvasLayout->addStretch(0);
    scroll->setWidget(canvas);

    // ---- 页头 ----
    auto* header = new QHBoxLayout();
    header->setSpacing(16);
    auto* logo = new QLabel(content);
    logo->setObjectName(QStringLiteral("welcomeLogo"));
    logo->setPixmap(QPixmap(QStringLiteral(":/icons/paperstudio-64.png"))
                        .scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    logo->setFixedSize(56, 56);
    header->addWidget(logo, 0, Qt::AlignTop);

    auto* titleBox = new QVBoxLayout();
    titleBox->setSpacing(2);
    auto* title = createLabel(QStringLiteral("welcomeTitle"), QStringLiteral("Thesium"));
    const QString version = QCoreApplication::applicationVersion();
    QString subtitleText =
        QStringLiteral("论文专用编辑器 · 像 Word 一样写，像 LaTeX 一样排");
    if (!version.isEmpty()) subtitleText += QStringLiteral(" · 版本 %1").arg(version);
    auto* subtitle = createLabel(QStringLiteral("welcomeSubtitle"), subtitleText);
    subtitle->setWordWrap(true);
    titleBox->addWidget(title);
    titleBox->addWidget(subtitle);
    header->addLayout(titleBox, 1);
    layout->addLayout(header);

    auto* intro = createLabel(
        QStringLiteral("welcomeIntro"),
        QStringLiteral("从下面选一种方式开始。已经写过的东西不会丢：最近文件与自动保存快照都还在。"));
    intro->setWordWrap(true);
    layout->addWidget(intro);

    // ---- 四选一卡片 ----
    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(14);
    QPushButton* newCard = createCard(
        QStringLiteral("welcomeNewButton"), QStringLiteral("新建空白论文"),
        QStringLiteral("从 ctexart 骨架开始，中文排版开箱可用"), QStringLiteral("Ctrl+N"));
    QPushButton* openCard = createCard(
        QStringLiteral("welcomeOpenButton"), QStringLiteral("打开已有文档"),
        QStringLiteral("打开 .tex 文件，接着上次的进度写"), QStringLiteral("Ctrl+O"));
    QPushButton* templateCard = createCard(
        QStringLiteral("welcomeTemplateButton"), QStringLiteral("从模板新建"),
        QStringLiteral("学位论文 / 期刊模板，套用后即可开始"), QStringLiteral("模板库"));
    QPushButton* sampleCard = createCard(
        QStringLiteral("welcomeSampleButton"), QStringLiteral("查看示例论文"),
        QStringLiteral("带公式、图表与引用的完整示例，可直接编译"), QStringLiteral("示例"));
    grid->addWidget(newCard, 0, 0);
    grid->addWidget(openCard, 0, 1);
    grid->addWidget(templateCard, 1, 0);
    grid->addWidget(sampleCard, 1, 1);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    layout->addLayout(grid);

    connect(newCard, &QPushButton::clicked, this, &WelcomePage::newDocumentRequested);
    connect(openCard, &QPushButton::clicked, this, &WelcomePage::openFileRequested);
    connect(templateCard, &QPushButton::clicked, this, &WelcomePage::newFromTemplateRequested);
    connect(sampleCard, &QPushButton::clicked, this, &WelcomePage::openSampleRequested);

    // ---- 最近文件 ----
    auto* recentTitle = createLabel(QStringLiteral("welcomeSectionTitle"),
                                    QStringLiteral("最近打开"));
    layout->addWidget(recentTitle);

    m_recentList = new QListWidget(content);
    m_recentList->setObjectName(QStringLiteral("welcomeRecentList"));
    m_recentList->setMaximumHeight(150);
    m_recentList->setMinimumHeight(64);
    m_recentList->setAlternatingRowColors(false);
    m_recentList->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(m_recentList);
    connect(m_recentList, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* item) {
                if (!item) return;
                const QString path = item->data(Qt::UserRole).toString();
                if (!path.isEmpty()) Q_EMIT openRecentRequested(path);
            });

    m_recentEmpty = createLabel(
        QStringLiteral("welcomeRecentEmpty"),
        QStringLiteral("还没有最近文件。新建或打开一篇后，这里会记住它。"));
    m_recentEmpty->setWordWrap(true);
    layout->addWidget(m_recentEmpty);

    // ---- 引擎状态 ----
    auto* engineCard = new QFrame(content);
    engineCard->setObjectName(QStringLiteral("welcomeEngineCard"));
    auto* engineLayout = new QHBoxLayout(engineCard);
    engineLayout->setContentsMargins(16, 12, 16, 12);
    engineLayout->setSpacing(12);
    m_engineLabel = createLabel(QStringLiteral("welcomeEngineStatus"),
                                QStringLiteral("正在检查编译引擎…"));
    m_engineLabel->setWordWrap(true);
    engineLayout->addWidget(m_engineLabel, 1);
    m_engineButton = new QPushButton(QStringLiteral("运行引擎自检"), engineCard);
    m_engineButton->setObjectName(QStringLiteral("welcomeEngineCheckButton"));
    m_engineButton->setCursor(Qt::PointingHandCursor);
    engineLayout->addWidget(m_engineButton, 0);
    connect(m_engineButton, &QPushButton::clicked, this, &WelcomePage::engineCheckRequested);
    layout->addWidget(engineCard);

    auto* note = createLabel(
        QStringLiteral("welcomeNote"),
        QStringLiteral("首次编译需要联网下载 LaTeX 宏包（约 2.8 GB）。"
                       "可在「设置 → 编译与引擎」配置国内镜像，或勾选「仅使用本地缓存」离线编译。"));
    note->setWordWrap(true);
    layout->addWidget(note);

    // ---- 底部 ----
    auto* footer = new QHBoxLayout();
    m_showOnStartup = new QCheckBox(QStringLiteral("启动时显示此页"), content);
    m_showOnStartup->setObjectName(QStringLiteral("welcomeShowOnStartup"));
    m_showOnStartup->setChecked(showOnStartup);
    connect(m_showOnStartup, &QCheckBox::toggled, this, &WelcomePage::showOnStartupChanged);
    footer->addWidget(m_showOnStartup);
    footer->addStretch(1);
    layout->addLayout(footer);
    layout->addStretch(1);

    // 初始为空态：最近文件区与「暂无」提示只显示一个。
    setRecentFiles({});
}

QLabel* WelcomePage::createLabel(const QString& objectName, const QString& text)
{
    auto* label = new QLabel(text, this);
    label->setObjectName(objectName);
    label->setAttribute(Qt::WA_StyledBackground, false);
    return label;
}

QPushButton* WelcomePage::createCard(const QString& objectName, const QString& title,
                                     const QString& description, const QString& hint)
{
    auto* card = new QPushButton(this);
    card->setObjectName(objectName);
    card->setProperty("welcomeCard", true);
    card->setCursor(Qt::PointingHandCursor);
    card->setMinimumHeight(108);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    card->setFocusPolicy(Qt::StrongFocus);

    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(18, 14, 18, 14);
    layout->setSpacing(4);

    auto* titleLabel = new QLabel(title, card);
    titleLabel->setObjectName(QStringLiteral("welcomeCardTitle"));
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* descLabel = new QLabel(description, card);
    descLabel->setObjectName(QStringLiteral("welcomeCardDesc"));
    descLabel->setWordWrap(true);
    descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto* hintLabel = new QLabel(hint, card);
    hintLabel->setObjectName(QStringLiteral("welcomeCardHint"));
    hintLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

    layout->addWidget(titleLabel);
    layout->addWidget(descLabel);
    layout->addStretch(1);
    layout->addWidget(hintLabel);
    return card;
}

void WelcomePage::setRecentFiles(const QStringList& paths)
{
    if (!m_recentList || !m_recentEmpty) return;
    m_recentList->clear();
    int shown = 0;
    for (const QString& path : paths) {
        if (shown >= 6) break;
        const QFileInfo info(path);
        if (!info.exists()) continue;
        auto* item = new QListWidgetItem(
            QStringLiteral("%1    %2").arg(info.fileName(), QDir::toNativeSeparators(info.absolutePath())),
            m_recentList);
        item->setData(Qt::UserRole, info.absoluteFilePath());
        item->setToolTip(QDir::toNativeSeparators(info.absoluteFilePath()));
        ++shown;
    }
    const bool empty = shown == 0;
    m_recentList->setVisible(!empty);
    m_recentEmpty->setVisible(empty);
}

void WelcomePage::setEngineStatus(bool ready, const QString& text)
{
    if (!m_engineLabel) return;
    m_engineLabel->setText(text);
    m_engineLabel->setProperty("engineReady", ready);
    m_engineLabel->style()->unpolish(m_engineLabel);
    m_engineLabel->style()->polish(m_engineLabel);
}

} // namespace paper
