#include "StyleManagerDialog.h"

#include "AppSettings.h"
#include "CitationFormatter.h"

#include <QAbstractItemView>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QUrl>
#include <QVBoxLayout>

namespace paper {

namespace {

constexpr char kEnabledStylesKey[] = "citation/enabledStyles";
constexpr char kEnsPathsKey[] = "citation/ensPaths";

} // namespace

StyleManagerDialog::StyleManagerDialog(QWidget* parent, const QString& stylesDir)
    : QDialog(parent),
      m_stylesDir(stylesDir.isEmpty() ? AppConfig::defaults().stylesDir : stylesDir) {
    setObjectName(QStringLiteral("styleManagerDialog"));
    setWindowTitle(QStringLiteral("样式管理"));
    resize(620, 460);

    QDir().mkpath(m_stylesDir);
    for (const QString& file : QDir(m_stylesDir).entryList(QStringList{QStringLiteral("*.csl")},
                                                           QDir::Files)) {
        m_repo.loadExternal(QDir(m_stylesDir).absoluteFilePath(file));
    }

    QSettings settings;
    QStringList enabled = settings.value(QLatin1String(kEnabledStylesKey)).toStringList();
    if (enabled.isEmpty()) enabled = builtinIds();
    m_ensPaths = settings.value(QLatin1String(kEnsPathsKey)).toStringList();

    auto* root = new QVBoxLayout(this);
    m_styleList = new QListWidget(this);
    m_styleList->setObjectName(QStringLiteral("styleManagerList"));
    m_styleList->setSelectionMode(QAbstractItemView::SingleSelection);
    for (const PaperStudio::Bib::CitationStyle& style : PaperStudio::Bib::CitationFormatter::styles()) {
        auto* item = new QListWidgetItem(style.name + QStringLiteral(" — ") + style.description,
                                         m_styleList);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(enabled.contains(style.id) ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, style.id);
        item->setToolTip(style.id);
    }
    for (const PaperStudio::Bib::csl::CslStyle& style : m_repo.styles()) {
        const QString id = style.id;
        if (builtinIds().contains(id)) continue;
        auto* item = new QListWidgetItem(style.name + QStringLiteral(" — ") + style.description,
                                         m_styleList);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(enabled.contains(id) ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, id);
        item->setToolTip(style.cslPath);
    }
    connect(m_styleList, &QListWidget::itemChanged, this, &StyleManagerDialog::onItemChanged);
    root->addWidget(m_styleList);

    m_note = new QLabel(this);
    m_note->setObjectName(QStringLiteral("styleManagerNote"));
    m_note->setWordWrap(true);
    m_note->setText(QStringLiteral(
        "说明：.csl 文件可导入并登记样式元数据；.ens 文件仅登记路径与启停状态，"
        "Thesium 不实现 .ens 解释器，也不会把 .ens 文件随安装包分发。"));
    root->addWidget(m_note);

    m_registered = new QLabel(this);
    m_registered->setObjectName(QStringLiteral("styleManagerEnsPaths"));
    m_registered->setWordWrap(true);
    refreshRegisteredLabel();
    root->addWidget(m_registered);

    auto* buttons = new QHBoxLayout();
    auto* importCsl = new QPushButton(QStringLiteral("导入 CSL 样式…"), this);
    importCsl->setObjectName(QStringLiteral("styleManagerImportCsl"));
    auto* registerEns = new QPushButton(QStringLiteral("登记 ENS 路径…"), this);
    registerEns->setObjectName(QStringLiteral("styleManagerRegisterEns"));
    auto* openDir = new QPushButton(QStringLiteral("打开 Styles 目录"), this);
    openDir->setObjectName(QStringLiteral("styleManagerOpenDir"));
    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    close->setObjectName(QStringLiteral("styleManagerClose"));
    buttons->addWidget(importCsl);
    buttons->addWidget(registerEns);
    buttons->addWidget(openDir);
    buttons->addStretch(1);
    buttons->addWidget(close);
    root->addLayout(buttons);

    connect(importCsl, &QPushButton::clicked, this, &StyleManagerDialog::onImportCsl);
    connect(registerEns, &QPushButton::clicked, this, &StyleManagerDialog::onRegisterEns);
    connect(openDir, &QPushButton::clicked, this, &StyleManagerDialog::onOpenStylesDir);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
}

QStringList StyleManagerDialog::builtinIds() {
    return PaperStudio::Bib::CitationFormatter::styleIds();
}

QStringList StyleManagerDialog::enabledStyleIds() const {
    QStringList ids;
    for (int i = 0; i < m_styleList->count(); ++i) {
        const QListWidgetItem* item = m_styleList->item(i);
        if (item && item->checkState() == Qt::Checked) ids << item->data(Qt::UserRole).toString();
    }
    return ids;
}

QStringList StyleManagerDialog::registeredEnsPaths() const {
    return m_ensPaths;
}

bool StyleManagerDialog::importCslFile(const QString& path, QString* error) {
    const QFileInfo source(path);
    if (!source.exists()) {
        if (error) *error = QStringLiteral("CSL 文件不存在：") + path;
        return false;
    }
    QDir().mkpath(m_stylesDir);
    const QString target = QDir(m_stylesDir).absoluteFilePath(source.fileName());
    if (source.absoluteFilePath() != QFileInfo(target).absoluteFilePath()) {
        if (QFile::exists(target)) QFile::remove(target);
        if (!QFile::copy(source.absoluteFilePath(), target)) {
            if (error) *error = QStringLiteral("无法复制 CSL 文件到 Styles 目录");
            return false;
        }
    }
    const QStringList before = m_repo.ids();
    const auto result = m_repo.loadExternal(target);
    if (!result.first) {
        if (error) *error = result.second;
        return false;
    }
    QString id = QFileInfo(target).completeBaseName();
    for (const QString& candidate : m_repo.ids()) {
        if (!before.contains(candidate)) {
            id = candidate;
            break;
        }
    }
    bool exists = false;
    for (int i = 0; i < m_styleList->count(); ++i) {
        if (m_styleList->item(i)->data(Qt::UserRole).toString() == id) {
            exists = true;
            break;
        }
    }
    if (!exists) {
        auto* item = new QListWidgetItem(QStringLiteral("外部样式 — ") + QFileInfo(target).fileName(),
                                         m_styleList);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, id);
        item->setToolTip(target);
    }
    persist();
    if (error) error->clear();
    return true;
}

bool StyleManagerDialog::registerEnsFile(const QString& path, QString* error) {
    const QFileInfo info(path);
    if (!info.exists()) {
        if (error) *error = QStringLiteral("ENS 文件不存在：") + path;
        return false;
    }
    const QString absolute = info.absoluteFilePath();
    if (!m_ensPaths.contains(absolute)) m_ensPaths << absolute;
    refreshRegisteredLabel();
    persist();
    if (error) error->clear();
    return true;
}

void StyleManagerDialog::setStyleEnabled(const QString& id, bool enabled) {
    for (int i = 0; i < m_styleList->count(); ++i) {
        QListWidgetItem* item = m_styleList->item(i);
        if (item && item->data(Qt::UserRole).toString() == id) {
            item->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
            return;
        }
    }
}

void StyleManagerDialog::onImportCsl() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("导入 CSL 样式"), m_stylesDir,
        QStringLiteral("CSL 样式 (*.csl);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!importCslFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), error);
    }
}

void StyleManagerDialog::onRegisterEns() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("登记 ENS 路径"), QString(),
        QStringLiteral("EndNote 样式 (*.ens);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    QString error;
    if (!registerEnsFile(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("登记失败"), error);
    }
}

void StyleManagerDialog::onOpenStylesDir() {
    QDir().mkpath(m_stylesDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_stylesDir));
}

void StyleManagerDialog::onItemChanged(QListWidgetItem*) {
    persist();
}

void StyleManagerDialog::persist() const {
    QSettings settings;
    settings.setValue(QLatin1String(kEnabledStylesKey), enabledStyleIds());
    settings.setValue(QLatin1String(kEnsPathsKey), m_ensPaths);
    settings.sync();
}

void StyleManagerDialog::refreshRegisteredLabel() const {
    if (m_ensPaths.isEmpty()) {
        m_registered->setText(QStringLiteral("已登记的 ENS 路径：无"));
    } else {
        m_registered->setText(QStringLiteral("已登记的 ENS 路径：\n")
                              + m_ensPaths.join(QStringLiteral("\n")));
    }
}

} // namespace paper
