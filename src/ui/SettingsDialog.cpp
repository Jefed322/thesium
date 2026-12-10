#include "SettingsDialog.h"

#include "KeymapDialog.h"

#include "AppPaths.h"
#include "EngineProfile.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QUrl>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QVBoxLayout>

namespace paper {

namespace {

struct SourceMeta {
    const char* key;
    const char* label;
};

const SourceMeta kSources[] = {
    {"crossref", "Crossref"},
    {"arxiv", "arXiv"},
    {"openalex", "OpenAlex"},
    {"pubmed", "PubMed"},
};

QLineEdit* lineEdit(QWidget* parent, const QString& text,
                    const QString& placeholder = QString()) {
    auto* edit = new QLineEdit(text, parent);
    if (!placeholder.isEmpty()) edit->setPlaceholderText(placeholder);
    return edit;
}

} // namespace

SettingsDialog::SettingsDialog(const AppConfig& config, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("设置"));
    resize(720, 720);

    auto* root = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    m_tabs->addTab(createGeneralTab(config), QStringLiteral("常规"));
    m_tabs->addTab(createEditorTab(config), QStringLiteral("编辑器"));
    m_tabs->addTab(createEngineTab(config), QStringLiteral("编译与引擎"));
    m_tabs->addTab(createKeymapTab(), QStringLiteral("快捷键与宏"));
    m_tabs->addTab(createSyncTab(config), QStringLiteral("同步后端"));
    m_tabs->addTab(createCollaborationTab(config), QStringLiteral("协作"));
    m_tabs->addTab(createUpdateTab(config), QStringLiteral("更新"));
    root->addWidget(m_tabs);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults,
        this);
    root->addWidget(m_buttonBox);

    connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_buttonBox, &QDialogButtonBox::clicked, this, [this](QAbstractButton* button) {
        if (m_buttonBox->standardButton(button) == QDialogButtonBox::RestoreDefaults) {
            restoreDefaults();
        }
    });
}

QWidget* SettingsDialog::createGeneralTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    m_themeMode = new QComboBox(page);
    m_themeMode->setObjectName(QStringLiteral("settingsThemeMode"));
    m_themeMode->addItem(QStringLiteral("浅色"), 0);
    m_themeMode->addItem(QStringLiteral("暗色"), 1);
    m_themeMode->addItem(QStringLiteral("跟随系统"), 2);
    m_themeMode->setCurrentIndex(m_themeMode->findData(config.themeMode));
    form->addRow(QStringLiteral("界面主题"), m_themeMode);
    form->addRow(new QLabel(
        QStringLiteral("切换后立即生效；「跟随系统」在启动时读取系统偏好"), page));

    m_tectonicEdit = lineEdit(page, config.tectonicPath,
                              QStringLiteral("留空则自动探测或使用 PATH"));
    auto* tectonicRow = new QHBoxLayout;
    tectonicRow->addWidget(m_tectonicEdit, 1);
    auto* browseTectonic = new QPushButton(QStringLiteral("浏览…"), page);
    tectonicRow->addWidget(browseTectonic);
    form->addRow(QStringLiteral("Tectonic 路径"), tectonicRow);

    m_pandocEdit = lineEdit(page, config.pandocPath,
                            QStringLiteral("留空则使用随包 pandoc 或 PATH"));
    auto* pandocRow = new QHBoxLayout;
    pandocRow->addWidget(m_pandocEdit, 1);
    auto* browsePandoc = new QPushButton(QStringLiteral("浏览…"), page);
    pandocRow->addWidget(browsePandoc);
    form->addRow(QStringLiteral("Pandoc 路径（Word 互转）"), pandocRow);

    m_libraryEdit = lineEdit(page, config.libraryPath);
    auto* libraryRow = new QHBoxLayout;
    libraryRow->addWidget(m_libraryEdit, 1);
    auto* browseLibrary = new QPushButton(QStringLiteral("浏览…"), page);
    libraryRow->addWidget(browseLibrary);
    form->addRow(QStringLiteral("本地文献库 (.bib)"), libraryRow);
    form->addRow(new QLabel(QStringLiteral("以下设置仅影响全局库；项目库位于各项目 .paperstudio/ 目录"), page));

    m_libraryScope = new QComboBox(page);
    m_libraryScope->setObjectName(QStringLiteral("libraryScopeCombo"));
    m_libraryScope->addItem(QStringLiteral("项目隔离（推荐）"),
                            static_cast<int>(LibraryScopeMode::Project));
    m_libraryScope->addItem(QStringLiteral("全局共享"),
                            static_cast<int>(LibraryScopeMode::Global));
    m_libraryScope->setCurrentIndex(
        m_libraryScope->findData(static_cast<int>(config.libraryScope)));
    form->addRow(QStringLiteral("文献库作用域"), m_libraryScope);

    m_autoSave = new QCheckBox(QStringLiteral("启用定时自动保存（崩溃恢复）"), page);
    m_autoSave->setChecked(config.autoSaveEnabled);
    form->addRow(QStringLiteral("自动保存"), m_autoSave);

    m_autoSaveInterval = new QSpinBox(page);
    m_autoSaveInterval->setRange(10, 3600);
    m_autoSaveInterval->setSuffix(QStringLiteral(" 秒"));
    m_autoSaveInterval->setValue(config.autoSaveIntervalSec);
    form->addRow(QStringLiteral("自动保存间隔"), m_autoSaveInterval);

    m_cacheTtl = new QSpinBox(page);
    m_cacheTtl->setRange(0, 168);
    m_cacheTtl->setSuffix(QStringLiteral(" 小时"));
    m_cacheTtl->setValue(config.cacheTtlHours);
    form->addRow(QStringLiteral("在线检索缓存"), m_cacheTtl);

    m_compileTimeout = new QSpinBox(page);
    m_compileTimeout->setRange(30, 1800);
    m_compileTimeout->setSuffix(QStringLiteral(" 秒"));
    m_compileTimeout->setValue(config.compileTimeoutSec);
    form->addRow(QStringLiteral("编译超时"), m_compileTimeout);

    // P2-13：此前设置页到处显示 LocalLow\PaperStudio 路径，却没有「配置文件夹」入口。
    auto* configRow = new QHBoxLayout;
    auto* configEdit = new QLineEdit(QDir::toNativeSeparators(apppaths::configDir()), page);
    configEdit->setObjectName(QStringLiteral("settingsConfigDir"));
    configEdit->setReadOnly(true);
    auto* openConfig = new QPushButton(QStringLiteral("打开"), page);
    openConfig->setObjectName(QStringLiteral("settingsOpenConfigDir"));
    configRow->addWidget(configEdit, 1);
    configRow->addWidget(openConfig);
    form->addRow(QStringLiteral("配置文件夹"), configRow);
    connect(openConfig, &QPushButton::clicked, this, [this]() {
        const QString dir = apppaths::configDir();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });

    auto* sourceGroup = new QGroupBox(QStringLiteral("在线数据源"), page);
    auto* sourceLayout = new QHBoxLayout(sourceGroup);
    for (int i = 0; i < 4; ++i) {
        m_sources[i] = new QCheckBox(QString::fromUtf8(kSources[i].label), sourceGroup);
        m_sources[i]->setChecked(config.enabledSources.contains(
            QString::fromUtf8(kSources[i].key)));
        sourceLayout->addWidget(m_sources[i]);
    }
    form->addRow(sourceGroup);

    connect(browseTectonic, &QPushButton::clicked, this, &SettingsDialog::browseTectonic);
    connect(browsePandoc, &QPushButton::clicked, this, &SettingsDialog::browsePandoc);
    connect(browseLibrary, &QPushButton::clicked, this, &SettingsDialog::browseLibrary);
    return page;
}

QWidget* SettingsDialog::createEditorTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    m_editorFont = lineEdit(page, config.editorFont,
                            QStringLiteral("留空则使用系统等宽字体"));
    m_editorFont->setObjectName(QStringLiteral("settingsEditorFont"));
    form->addRow(QStringLiteral("编辑器字体"), m_editorFont);

    m_colorScheme = new QComboBox(page);
    m_colorScheme->setObjectName(QStringLiteral("settingsColorScheme"));
    m_colorScheme->addItem(QStringLiteral("现代"), QStringLiteral("modern"));
    m_colorScheme->addItem(QStringLiteral("柔和"), QStringLiteral("soft"));
    m_colorScheme->setCurrentIndex(m_colorScheme->findData(config.colorScheme));
    form->addRow(QStringLiteral("配色方案"), m_colorScheme);

    m_spellLanguage = new QComboBox(page);
    m_spellLanguage->setObjectName(QStringLiteral("settingsSpellLanguage"));
    m_spellLanguage->addItem(QStringLiteral("中文"), QStringLiteral("zh_CN"));
    m_spellLanguage->addItem(QStringLiteral("英语"), QStringLiteral("en_US"));
    m_spellLanguage->setCurrentIndex(m_spellLanguage->findData(config.spellLanguage));
    form->addRow(QStringLiteral("拼写语言"), m_spellLanguage);

    m_autoRestore = new QCheckBox(QStringLiteral("启动时恢复未保存缓冲区"), page);
    m_completion = new QCheckBox(QStringLiteral("启用自动补全"), page);
    m_folding = new QCheckBox(QStringLiteral("启用代码折叠"), page);
    m_lint = new QCheckBox(QStringLiteral("启用实时诊断"), page);
    m_symbolPanel = new QCheckBox(QStringLiteral("显示符号面板"), page);
    m_autoRestore->setChecked(config.autoRestoreBuffer);
    m_completion->setChecked(config.enableCompletion);
    m_folding->setChecked(config.enableFolding);
    m_lint->setChecked(config.enableLint);
    m_symbolPanel->setChecked(config.showSymbolPanel);
    form->addRow(m_autoRestore);
    form->addRow(m_completion);
    form->addRow(m_folding);
    form->addRow(m_lint);
    form->addRow(m_symbolPanel);
    return page;
}

QWidget* SettingsDialog::createEngineTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    m_engineProfile = new QComboBox(page);
    m_engineProfile->setObjectName(QStringLiteral("settingsEngineProfile"));
    m_engineProfile->addItem(QStringLiteral("Tectonic（内置，自动下载宏包）"),
                             QStringLiteral("tectonic"));
    m_engineProfile->addItem(QStringLiteral("本机 XeLaTeX（TeX Live / MiKTeX）"),
                             QStringLiteral("xelatex"));
    m_engineProfile->setCurrentIndex(m_engineProfile->findData(config.engineProfile));
    form->addRow(QStringLiteral("编译引擎"), m_engineProfile);

    auto* engineRow = new QHBoxLayout;
    m_enginePath = lineEdit(page, config.enginePath,
                            QStringLiteral("留空则自动探测本机 TeX 安装，再从 PATH 查找"));
    m_enginePath->setObjectName(QStringLiteral("settingsEnginePath"));
    engineRow->addWidget(m_enginePath, 1);
    auto* detectEngine = new QPushButton(QStringLiteral("检测本机…"), page);
    detectEngine->setObjectName(QStringLiteral("settingsDetectEngine"));
    detectEngine->setToolTip(QStringLiteral("扫描 TeX Live / MiKTeX / Tectonic 并填入路径"));
    engineRow->addWidget(detectEngine);
    auto* browseEngine = new QPushButton(QStringLiteral("浏览…"), page);
    engineRow->addWidget(browseEngine);
    form->addRow(QStringLiteral("可执行文件"), engineRow);
    form->addRow(new QLabel(
        QStringLiteral("本机已装 TeX Live / MiKTeX 时，直接用它的 XeLaTeX 即可，"
                       "不必下载 Tectonic 的 2.8 GB 宏包。"),
        page));

    connect(detectEngine, &QPushButton::clicked, this,
            &SettingsDialog::detectInstalledEngines);
    connect(browseEngine, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择编译引擎可执行文件"), m_enginePath->text(),
#if defined(Q_OS_WIN)
            QStringLiteral("可执行文件 (*.exe);;所有文件 (*.*)"));
#else
            QStringLiteral("所有文件 (*)"));
#endif
        if (!path.isEmpty()) m_enginePath->setText(QDir::toNativeSeparators(path));
    });
    connect(m_engineProfile, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateEngineProfileUi(); });

    m_encoding = new QComboBox(page);
    m_encoding->setObjectName(QStringLiteral("settingsEncoding"));
    m_encoding->addItem(QStringLiteral("UTF-8"), QStringLiteral("UTF-8"));
    m_encoding->addItem(QStringLiteral("GB18030"), QStringLiteral("GB18030"));
    m_encoding->setCurrentIndex(m_encoding->findData(config.encoding));
    form->addRow(QStringLiteral("工作副本编码"), m_encoding);

    m_gbtAuthorLimit = new QSpinBox(page);
    m_gbtAuthorLimit->setObjectName(QStringLiteral("settingsGbtAuthorLimit"));
    m_gbtAuthorLimit->setRange(1, 20);
    m_gbtAuthorLimit->setValue(config.gbtAuthorLimit);
    form->addRow(QStringLiteral("GB/T 作者上限"), m_gbtAuthorLimit);

    m_gbtMarkerSpace = new QCheckBox(QStringLiteral("文献类型标识前留空格"), page);
    m_gbtMarkerSpace->setChecked(config.gbtSpaceBeforeMarker);
    form->addRow(m_gbtMarkerSpace);

    m_gbtEtAl = lineEdit(page, config.gbtEtAl);
    m_gbtEtAl->setObjectName(QStringLiteral("settingsGbtEtAl"));
    form->addRow(QStringLiteral("GB/T 省略作者写法"), m_gbtEtAl);

    m_gbtWebDate = new QCheckBox(QStringLiteral("电子文献显示引用日期"), page);
    m_gbtWebDate->setChecked(config.gbtWebAccessDate);
    form->addRow(m_gbtWebDate);

    m_stylesDir = lineEdit(page, config.stylesDir);
    m_stylesDir->setObjectName(QStringLiteral("settingsStylesDir"));
    form->addRow(QStringLiteral("样式目录"), m_stylesDir);
    form->addRow(new QLabel(QStringLiteral(".ens 仅登记路径与启停，不解释、不随包分发。"), page));

    // ---- P2-12 / P2-13：宏包缓存目录、镜像与离线模式（仅 Tectonic 生效）----
    m_tectonicOnlyBox = new QWidget(page);
    auto* tectonicForm = new QFormLayout(m_tectonicOnlyBox);
    tectonicForm->setContentsMargins(0, 0, 0, 0);

    m_bundleCacheDir = lineEdit(m_tectonicOnlyBox, config.bundleCacheDir,
                                QStringLiteral("留空则使用 Tectonic 默认缓存目录"));
    m_bundleCacheDir->setObjectName(QStringLiteral("settingsBundleCacheDir"));
    auto* cacheRow = new QHBoxLayout;
    cacheRow->addWidget(m_bundleCacheDir, 1);
    auto* browseCache = new QPushButton(QStringLiteral("浏览…"), m_tectonicOnlyBox);
    auto* openCache = new QPushButton(QStringLiteral("打开"), m_tectonicOnlyBox);
    auto* clearCache = new QPushButton(QStringLiteral("清理缓存"), m_tectonicOnlyBox);
    clearCache->setObjectName(QStringLiteral("settingsClearBundleCache"));
    cacheRow->addWidget(browseCache);
    cacheRow->addWidget(openCache);
    cacheRow->addWidget(clearCache);
    tectonicForm->addRow(QStringLiteral("宏包缓存目录"), cacheRow);
    tectonicForm->addRow(new QLabel(QStringLiteral(
                     "首次编译需要下载宏包（完整 bundle 约 2.8 GB）。把缓存目录放到空间充足的磁盘，"
                     "或先用一次编译把缓存建好再拷贝到其他机器。"),
                 m_tectonicOnlyBox));

    connect(browseCache, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("选择宏包缓存目录"), m_bundleCacheDir->text());
        if (!dir.isEmpty()) m_bundleCacheDir->setText(QDir::toNativeSeparators(dir));
    });
    connect(openCache, &QPushButton::clicked, this, [this]() {
        QString dir = m_bundleCacheDir->text().trimmed();
        if (dir.isEmpty()) dir = apppaths::defaultBundleCacheDir();
        QDir().mkpath(dir);
        QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
    });
    connect(clearCache, &QPushButton::clicked, this, [this]() {
        QString dir = m_bundleCacheDir->text().trimmed();
        if (dir.isEmpty()) dir = apppaths::defaultBundleCacheDir();
        if (!QFileInfo::exists(dir)) {
            QMessageBox::information(this, QStringLiteral("清理宏包缓存"),
                                     QStringLiteral("缓存目录还不存在，无需清理。"));
            return;
        }
        const auto answer = QMessageBox::question(
            this, QStringLiteral("清理宏包缓存"),
            QStringLiteral("将清空以下目录中的缓存文件：\n%1\n\n"
                           "删除后下一次编译需要重新下载宏包，确定继续？")
                .arg(QDir::toNativeSeparators(dir)));
        if (answer != QMessageBox::Yes) return;
        QDir cache(dir);
        bool ok = true;
        for (const QFileInfo& entry : cache.entryInfoList(
                 QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
            if (entry.isDir()) {
                QDir sub(entry.absoluteFilePath());
                ok = sub.removeRecursively() && ok;
            } else {
                ok = cache.remove(entry.fileName()) && ok;
            }
        }
        QMessageBox::information(this, QStringLiteral("清理宏包缓存"),
                                 ok ? QStringLiteral("缓存已清空。")
                                    : QStringLiteral("部分文件无法删除，可能正被编译进程占用。"));
    });

    m_bundleMirror = lineEdit(m_tectonicOnlyBox, config.bundleMirrorUrl,
                              QStringLiteral("留空使用官方默认；可填镜像 bundle 地址"));
    m_bundleMirror->setObjectName(QStringLiteral("settingsBundleMirror"));
    tectonicForm->addRow(QStringLiteral("宏包镜像地址"), m_bundleMirror);

    m_bundleOffline = new QCheckBox(QStringLiteral("仅使用本地缓存（离线编译，缺包即失败）"),
                                    m_tectonicOnlyBox);
    m_bundleOffline->setObjectName(QStringLiteral("settingsBundleOffline"));
    m_bundleOffline->setChecked(config.bundleOffline);
    tectonicForm->addRow(m_bundleOffline);

    form->addRow(m_tectonicOnlyBox);
    updateEngineProfileUi();
    return page;
}

void SettingsDialog::updateEngineProfileUi()
{
    const bool tectonic =
        m_engineProfile->currentData().toString() == QStringLiteral("tectonic");
    if (m_tectonicOnlyBox) m_tectonicOnlyBox->setEnabled(tectonic);
    if (m_tectonicOnlyBox) {
        m_tectonicOnlyBox->setToolTip(
            tectonic ? QString()
                     : QStringLiteral("本机 XeLaTeX 的宏包由发行版管理，"
                                      "缓存目录与镜像只对 Tectonic 生效。"));
    }
}

void SettingsDialog::detectInstalledEngines()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QList<paper::InstalledEngine> engines =
        paper::EngineProfileResolver::detectInstalledEngines(2500);
    QApplication::restoreOverrideCursor();

    if (engines.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("未检测到本机引擎"),
            QStringLiteral(
                "没有在 PATH、C:\\texlive 或 MiKTeX 的常见安装位置找到可用的 TeX 引擎。\n\n"
                "可以：\n"
                "1. 安装 TeX Live 或 MiKTeX（含 ctex 宏包），再点一次「检测本机…」；\n"
                "2. 或继续使用内置 Tectonic（首次编译会下载宏包）；\n"
                "3. 或用「浏览…」手动指定 xelatex.exe。"));
        return;
    }

    QStringList labels;
    for (const paper::InstalledEngine& engine : engines) {
        labels << QStringLiteral("%1\n    %2")
                      .arg(engine.displayName(), QDir::toNativeSeparators(engine.path));
    }
    bool ok = false;
    const QString chosen = QInputDialog::getItem(
        this, QStringLiteral("检测到 %1 个本机引擎").arg(engines.size()),
        QStringLiteral("选择要使用的引擎（切换后立即用于编译）："), labels, 0, false, &ok);
    if (!ok || chosen.isEmpty()) return;

    const int index = labels.indexOf(chosen);
    if (index < 0 || index >= engines.size()) return;
    const paper::InstalledEngine& engine = engines.at(index);

    m_engineProfile->setCurrentIndex(m_engineProfile->findData(engine.profileId));
    m_enginePath->setText(QDir::toNativeSeparators(engine.path));
    updateEngineProfileUi();
}

QWidget* SettingsDialog::createKeymapTab() {
    auto* page = new QWidget(this);
    auto* root = new QVBoxLayout(page);
    root->addWidget(new QLabel(QStringLiteral("自定义快捷键、录制宏与管理代码片段。"), page));
    auto* open = new QPushButton(QStringLiteral("打开快捷键与宏…"), page);
    open->setObjectName(QStringLiteral("settingsOpenKeymap"));
    connect(open, &QPushButton::clicked, this, [this]() {
        KeymapDialog dialog(this);
        dialog.exec();
    });
    root->addWidget(open);
    root->addStretch(1);
    return page;
}

QWidget* SettingsDialog::createSyncTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* root = new QVBoxLayout(page);
    auto* form = new QFormLayout;

    m_syncBackend = new QComboBox(page);
    m_syncBackend->addItem(QStringLiteral("本地目录"), QStringLiteral("local"));
    m_syncBackend->addItem(QStringLiteral("WebDAV"), QStringLiteral("webdav"));
    m_syncBackend->addItem(QStringLiteral("Amazon S3 / 兼容对象存储"), QStringLiteral("s3"));
    m_syncBackend->setCurrentIndex(m_syncBackend->findData(config.syncBackend));
    form->addRow(QStringLiteral("后端类型"), m_syncBackend);

    m_syncTimeout = new QSpinBox(page);
    m_syncTimeout->setRange(5, 120);
    m_syncTimeout->setSuffix(QStringLiteral(" 秒"));
    m_syncTimeout->setValue(qBound(5, config.syncTimeoutMs / 1000, 120));
    form->addRow(QStringLiteral("请求超时"), m_syncTimeout);

    m_syncPages = new QStackedWidget(page);

    auto* localPage = new QWidget(m_syncPages);
    auto* localForm = new QFormLayout(localPage);
    m_syncRootEdit = lineEdit(localPage, config.syncRootDir);
    auto* syncRow = new QHBoxLayout;
    syncRow->addWidget(m_syncRootEdit, 1);
    auto* browseSync = new QPushButton(QStringLiteral("浏览…"), localPage);
    syncRow->addWidget(browseSync);
    localForm->addRow(QStringLiteral("同步目录"), syncRow);
    localForm->addRow(new QLabel(QStringLiteral("目录中的文件与 .paper-sync-state.json 共同构成远端状态。"), localPage));
    m_syncPages->addWidget(localPage);

    auto* davPage = new QWidget(m_syncPages);
    auto* davForm = new QFormLayout(davPage);
    m_webdavUrl = lineEdit(davPage, config.webdavUrl,
                           QStringLiteral("https://host/remote.php/dav/files/user/PaperStudio"));
    m_webdavUser = lineEdit(davPage, config.webdavUsername);
    m_webdavPass = lineEdit(davPage, config.webdavPassword);
    m_webdavPass->setEchoMode(QLineEdit::Password);
    m_webdavToken = lineEdit(davPage, config.webdavBearerToken);
    m_webdavToken->setEchoMode(QLineEdit::Password);
    m_webdavIgnoreSsl = new QCheckBox(QStringLiteral("忽略 TLS 证书错误（仅测试环境）"), davPage);
    m_webdavIgnoreSsl->setChecked(config.webdavIgnoreSslErrors);
    davForm->addRow(QStringLiteral("服务 URL"), m_webdavUrl);
    davForm->addRow(QStringLiteral("用户名"), m_webdavUser);
    davForm->addRow(QStringLiteral("密码"), m_webdavPass);
    davForm->addRow(new QLabel(QStringLiteral("密码可用环境变量 PAPERSTUDIO_WEBDAV_PASSWORD 覆盖。"), davPage));
    davForm->addRow(QStringLiteral("Bearer Token"), m_webdavToken);
    davForm->addRow(m_webdavIgnoreSsl);
    m_syncPages->addWidget(davPage);

    auto* s3Page = new QWidget(m_syncPages);
    auto* s3Form = new QFormLayout(s3Page);
    m_s3Endpoint = lineEdit(s3Page, config.s3Endpoint, QStringLiteral("http://127.0.0.1:9000"));
    m_s3Region = lineEdit(s3Page, config.s3Region);
    m_s3Bucket = lineEdit(s3Page, config.s3Bucket);
    m_s3AccessKey = lineEdit(s3Page, config.s3AccessKey);
    m_s3SecretKey = lineEdit(s3Page, config.s3SecretKey);
    m_s3SecretKey->setEchoMode(QLineEdit::Password);
    m_s3SessionToken = lineEdit(s3Page, config.s3SessionToken);
    m_s3SessionToken->setEchoMode(QLineEdit::Password);
    m_s3Prefix = lineEdit(s3Page, config.s3Prefix, QStringLiteral("PaperStudio/"));
    m_s3PathStyle = new QCheckBox(QStringLiteral("使用 path-style 寻址（MinIO/自定义端点推荐）"), s3Page);
    m_s3PathStyle->setChecked(config.s3UsePathStyle);
    m_s3IgnoreSsl = new QCheckBox(QStringLiteral("忽略 TLS 证书错误（仅测试环境）"), s3Page);
    m_s3IgnoreSsl->setChecked(config.s3IgnoreSslErrors);
    s3Form->addRow(QStringLiteral("Endpoint"), m_s3Endpoint);
    s3Form->addRow(QStringLiteral("Region"), m_s3Region);
    s3Form->addRow(QStringLiteral("Bucket"), m_s3Bucket);
    s3Form->addRow(QStringLiteral("Access Key"), m_s3AccessKey);
    s3Form->addRow(QStringLiteral("Secret Key"), m_s3SecretKey);
    s3Form->addRow(new QLabel(QStringLiteral("密钥可用环境变量 PAPERSTUDIO_S3_SECRET_KEY 覆盖。"), s3Page));
    s3Form->addRow(QStringLiteral("Session Token"), m_s3SessionToken);
    s3Form->addRow(QStringLiteral("Key 前缀"), m_s3Prefix);
    s3Form->addRow(m_s3PathStyle);
    s3Form->addRow(m_s3IgnoreSsl);
    m_syncPages->addWidget(s3Page);

    onSyncBackendChanged(m_syncBackend->currentIndex());
    root->addLayout(form);
    root->addWidget(m_syncPages, 1);

    connect(browseSync, &QPushButton::clicked, this, &SettingsDialog::browseSyncRoot);
    connect(m_syncBackend, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsDialog::onSyncBackendChanged);
    return page;
}

QWidget* SettingsDialog::createCollaborationTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    m_collabEnabled = new QCheckBox(QStringLiteral("启用实时协作（CRDT）"), page);
    m_collabEnabled->setChecked(config.collaborationEnabled);
    form->addRow(m_collabEnabled);

    m_collabUrl = lineEdit(page, config.collaborationUrl,
                           QStringLiteral("https://collab.example.com"));
    m_collabToken = lineEdit(page, config.collaborationToken);
    m_collabToken->setEchoMode(QLineEdit::Password);
    m_collabUserId = lineEdit(page, config.collaborationUserId);
    m_collabDisplayName = lineEdit(page, config.collaborationDisplayName);
    m_collabColor = lineEdit(page, config.collaborationColor);
    m_collabPoll = new QSpinBox(page);
    m_collabPoll->setRange(1, 60);
    m_collabPoll->setSuffix(QStringLiteral(" 秒"));
    m_collabPoll->setValue(qBound(1, config.collaborationPollSec, 60));
    m_collabIgnoreSsl = new QCheckBox(QStringLiteral("忽略 TLS 证书错误（仅测试环境）"), page);
    m_collabIgnoreSsl->setChecked(config.collaborationIgnoreSslErrors);
    m_collabRealtime = new QCheckBox(QStringLiteral("WebSocket 实时协作（关闭则退回 HTTP 轮询）"), page);
    m_collabRealtime->setChecked(config.collaborationRealtime);

    form->addRow(QStringLiteral("服务地址"), m_collabUrl);
    form->addRow(QStringLiteral("访问令牌"), m_collabToken);
    form->addRow(new QLabel(QStringLiteral("令牌可用环境变量 PAPERSTUDIO_COLLAB_TOKEN 覆盖。"), page));
    form->addRow(QStringLiteral("用户 ID"), m_collabUserId);
    form->addRow(QStringLiteral("显示名"), m_collabDisplayName);
    form->addRow(QStringLiteral("光标颜色 (#RRGGBB)"), m_collabColor);
    form->addRow(QStringLiteral("轮询间隔"), m_collabPoll);
    form->addRow(m_collabIgnoreSsl);
    form->addRow(m_collabRealtime);
    form->addRow(new QLabel(
        QStringLiteral("协作基于 RGA 序列 CRDT：本地编辑回写源码，远端操作经变换后套用到同一份 LaTeX 源码。"), page));
    return page;
}

QWidget* SettingsDialog::createUpdateTab(const AppConfig& config) {
    auto* page = new QWidget(this);
    auto* form = new QFormLayout(page);

    m_autoUpdate = new QCheckBox(QStringLiteral("启动时自动检查更新"), page);
    m_autoUpdate->setChecked(config.autoUpdateEnabled);
    form->addRow(m_autoUpdate);

    m_updateManifestUrl = lineEdit(page, config.updateManifestUrl,
                                   QStringLiteral("https://example.com/paperstudio/update-manifest.json"));
    m_updateCheckHours = new QSpinBox(page);
    m_updateCheckHours->setRange(1, 720);
    m_updateCheckHours->setSuffix(QStringLiteral(" 小时"));
    m_updateCheckHours->setValue(qBound(1, config.updateCheckHours, 720));
    form->addRow(QStringLiteral("更新清单 URL"), m_updateManifestUrl);
    form->addRow(QStringLiteral("检查间隔"), m_updateCheckHours);
    form->addRow(new QLabel(
        QStringLiteral("清单为 JSON，含 version/downloadUrl/sha256/size；下载后会校验 SHA-256 再交给安装器。"), page));
    return page;
}

void SettingsDialog::setCurrentTab(int index) {
    if (m_tabs) m_tabs->setCurrentIndex(index);
}

AppConfig SettingsDialog::config() const {
    AppConfig result;
    result.tectonicPath = m_tectonicEdit->text().trimmed();
    result.pandocPath = m_pandocEdit->text().trimmed();
    result.libraryPath = m_libraryEdit->text().trimmed();
    for (int i = 0; i < 4; ++i) {
        if (m_sources[i] && m_sources[i]->isChecked()) {
            result.enabledSources << QString::fromUtf8(kSources[i].key);
        }
    }
    result.cacheTtlHours = m_cacheTtl->value();
    result.compileTimeoutSec = m_compileTimeout->value();
    result.libraryScope = m_libraryScope->currentData().toInt()
                              == static_cast<int>(LibraryScopeMode::Global)
                              ? LibraryScopeMode::Global : LibraryScopeMode::Project;
    result.autoSaveEnabled = m_autoSave->isChecked();
    result.autoSaveIntervalSec = m_autoSaveInterval->value();

    result.syncBackend = m_syncBackend->currentData().toString();
    result.syncTimeoutMs = m_syncTimeout->value() * 1000;
    result.syncRootDir = m_syncRootEdit->text().trimmed();
    result.webdavUrl = m_webdavUrl->text().trimmed();
    result.webdavUsername = m_webdavUser->text().trimmed();
    result.webdavPassword = m_webdavPass->text();
    result.webdavBearerToken = m_webdavToken->text().trimmed();
    result.webdavIgnoreSslErrors = m_webdavIgnoreSsl->isChecked();
    result.s3Endpoint = m_s3Endpoint->text().trimmed();
    result.s3Region = m_s3Region->text().trimmed();
    result.s3Bucket = m_s3Bucket->text().trimmed();
    result.s3AccessKey = m_s3AccessKey->text().trimmed();
    result.s3SecretKey = m_s3SecretKey->text();
    result.s3SessionToken = m_s3SessionToken->text();
    result.s3Prefix = m_s3Prefix->text().trimmed();
    result.s3UsePathStyle = m_s3PathStyle->isChecked();
    result.s3IgnoreSslErrors = m_s3IgnoreSsl->isChecked();

    result.collaborationEnabled = m_collabEnabled->isChecked();
    result.collaborationUrl = m_collabUrl->text().trimmed();
    result.collaborationToken = m_collabToken->text().trimmed();
    result.collaborationUserId = m_collabUserId->text().trimmed();
    result.collaborationDisplayName = m_collabDisplayName->text().trimmed();
    result.collaborationColor = m_collabColor->text().trimmed();
    result.collaborationPollSec = m_collabPoll->value();
    result.collaborationIgnoreSslErrors = m_collabIgnoreSsl->isChecked();
    result.collaborationRealtime = m_collabRealtime->isChecked();

    result.autoUpdateEnabled = m_autoUpdate->isChecked();
    result.updateManifestUrl = m_updateManifestUrl->text().trimmed();
    result.updateCheckHours = m_updateCheckHours->value();

    result.editorFont = m_editorFont->text().trimmed();
    result.themeMode = m_themeMode->currentData().toInt();
    result.colorScheme = m_colorScheme->currentData().toString();
    result.spellLanguage = m_spellLanguage->currentData().toString();
    result.autoRestoreBuffer = m_autoRestore->isChecked();
    result.enableCompletion = m_completion->isChecked();
    result.enableFolding = m_folding->isChecked();
    result.enableLint = m_lint->isChecked();
    result.showSymbolPanel = m_symbolPanel->isChecked();
    result.engineProfile = m_engineProfile->currentData().toString();
    result.enginePath = m_enginePath->text().trimmed();
    result.encoding = m_encoding->currentData().toString();
    result.gbtAuthorLimit = m_gbtAuthorLimit->value();
    result.gbtSpaceBeforeMarker = m_gbtMarkerSpace->isChecked();
    result.gbtEtAl = m_gbtEtAl->text().trimmed();
    result.gbtWebAccessDate = m_gbtWebDate->isChecked();
    result.stylesDir = m_stylesDir->text().trimmed();
    result.bundleCacheDir = m_bundleCacheDir->text().trimmed();
    result.bundleMirrorUrl = m_bundleMirror->text().trimmed();
    result.bundleOffline = m_bundleOffline->isChecked();
    return result;
}

void SettingsDialog::onSyncBackendChanged(int index) {
    if (!m_syncBackend || !m_syncPages) return;
    const QString backend = m_syncBackend->itemData(index).toString();
    if (backend == QStringLiteral("webdav")) m_syncPages->setCurrentIndex(1);
    else if (backend == QStringLiteral("s3")) m_syncPages->setCurrentIndex(2);
    else m_syncPages->setCurrentIndex(0);
}

void SettingsDialog::browseTectonic() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 Tectonic 可执行文件"), m_tectonicEdit->text(),
        QStringLiteral("可执行文件 (*.exe);;所有文件 (*.*)"));
    if (!path.isEmpty()) m_tectonicEdit->setText(path);
}

void SettingsDialog::browsePandoc() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择 Pandoc 可执行文件"), m_pandocEdit->text(),
        QStringLiteral("可执行文件 (*.exe);;所有文件 (*.*)"));
    if (!path.isEmpty()) m_pandocEdit->setText(path);
}

void SettingsDialog::browseLibrary() {
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("选择本地文献库"), m_libraryEdit->text(),
        QStringLiteral("BibTeX (*.bib);;所有文件 (*.*)"));
    if (!path.isEmpty()) m_libraryEdit->setText(path);
}

void SettingsDialog::browseSyncRoot() {
    const QString path = QFileDialog::getExistingDirectory(
        this, QStringLiteral("选择同步目录"), m_syncRootEdit->text());
    if (!path.isEmpty()) m_syncRootEdit->setText(path);
}

void SettingsDialog::restoreDefaults() {
    const AppConfig defaults = AppConfig::defaults();
    m_tectonicEdit->setText(defaults.tectonicPath);
    m_pandocEdit->setText(defaults.pandocPath);
    m_libraryEdit->setText(defaults.libraryPath);
    m_cacheTtl->setValue(defaults.cacheTtlHours);
    m_compileTimeout->setValue(defaults.compileTimeoutSec);
    m_libraryScope->setCurrentIndex(
        m_libraryScope->findData(static_cast<int>(defaults.libraryScope)));
    m_autoSave->setChecked(defaults.autoSaveEnabled);
    m_autoSaveInterval->setValue(defaults.autoSaveIntervalSec);
    for (int i = 0; i < 4; ++i) {
        if (m_sources[i]) {
            m_sources[i]->setChecked(defaults.enabledSources.contains(
                QString::fromUtf8(kSources[i].key)));
        }
    }

    m_syncBackend->setCurrentIndex(m_syncBackend->findData(defaults.syncBackend));
    m_syncTimeout->setValue(qBound(5, defaults.syncTimeoutMs / 1000, 120));
    m_syncRootEdit->setText(defaults.syncRootDir);
    m_webdavUrl->setText(defaults.webdavUrl);
    m_webdavUser->setText(defaults.webdavUsername);
    m_webdavPass->clear();
    m_webdavToken->clear();
    m_webdavIgnoreSsl->setChecked(defaults.webdavIgnoreSslErrors);
    m_s3Endpoint->setText(defaults.s3Endpoint);
    m_s3Region->setText(defaults.s3Region);
    m_s3Bucket->setText(defaults.s3Bucket);
    m_s3AccessKey->setText(defaults.s3AccessKey);
    m_s3SecretKey->clear();
    m_s3SessionToken->clear();
    m_s3Prefix->setText(defaults.s3Prefix);
    m_s3PathStyle->setChecked(defaults.s3UsePathStyle);
    m_s3IgnoreSsl->setChecked(defaults.s3IgnoreSslErrors);
    onSyncBackendChanged(m_syncBackend->currentIndex());

    m_collabEnabled->setChecked(defaults.collaborationEnabled);
    m_collabUrl->setText(defaults.collaborationUrl);
    m_collabToken->clear();
    m_collabUserId->setText(defaults.collaborationUserId);
    m_collabDisplayName->setText(defaults.collaborationDisplayName);
    m_collabColor->setText(defaults.collaborationColor);
    m_collabPoll->setValue(defaults.collaborationPollSec);
    m_collabIgnoreSsl->setChecked(defaults.collaborationIgnoreSslErrors);
    m_collabRealtime->setChecked(defaults.collaborationRealtime);

    m_autoUpdate->setChecked(defaults.autoUpdateEnabled);
    m_updateManifestUrl->setText(defaults.updateManifestUrl);
    m_updateCheckHours->setValue(defaults.updateCheckHours);

    m_editorFont->setText(defaults.editorFont);
    m_themeMode->setCurrentIndex(m_themeMode->findData(defaults.themeMode));
    m_colorScheme->setCurrentIndex(m_colorScheme->findData(defaults.colorScheme));
    m_spellLanguage->setCurrentIndex(m_spellLanguage->findData(defaults.spellLanguage));
    m_autoRestore->setChecked(defaults.autoRestoreBuffer);
    m_completion->setChecked(defaults.enableCompletion);
    m_folding->setChecked(defaults.enableFolding);
    m_lint->setChecked(defaults.enableLint);
    m_symbolPanel->setChecked(defaults.showSymbolPanel);
    m_engineProfile->setCurrentIndex(m_engineProfile->findData(defaults.engineProfile));
    m_enginePath->setText(defaults.enginePath);
    m_encoding->setCurrentIndex(m_encoding->findData(defaults.encoding));
    m_gbtAuthorLimit->setValue(defaults.gbtAuthorLimit);
    m_gbtMarkerSpace->setChecked(defaults.gbtSpaceBeforeMarker);
    m_gbtEtAl->setText(defaults.gbtEtAl);
    m_gbtWebDate->setChecked(defaults.gbtWebAccessDate);
    m_stylesDir->setText(defaults.stylesDir);
}

} // namespace paper
