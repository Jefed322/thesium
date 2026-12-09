#include "EngineCheckDialog.h"

#include "AppPaths.h"
#include "CompileService.h"
#include "EngineProfile.h"

#include <QApplication>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFont>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProgressDialog>
#include <QPushButton>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTemporaryDir>
#include <QThread>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <memory>

namespace paper {

namespace {

QString levelText(EngineCheckItem::Level level)
{
    switch (level) {
    case EngineCheckItem::Ok: return QStringLiteral("通过");
    case EngineCheckItem::Warn: return QStringLiteral("注意");
    case EngineCheckItem::Fail: return QStringLiteral("失败");
    case EngineCheckItem::Skip: return QStringLiteral("跳过");
    }
    return QString();
}

QColor levelColor(EngineCheckItem::Level level)
{
    switch (level) {
    case EngineCheckItem::Ok: return QColor(QStringLiteral("#15803D"));
    case EngineCheckItem::Warn: return QColor(QStringLiteral("#B45309"));
    case EngineCheckItem::Fail: return QColor(QStringLiteral("#B91C1C"));
    case EngineCheckItem::Skip: return QColor(QStringLiteral("#64748B"));
    }
    return QColor(QStringLiteral("#334155"));
}

QString tail(const QString& text, int lines = 12)
{
    const QStringList all = text.split(QLatin1Char('\n'));
    return all.mid(qMax(0, all.size() - lines)).join(QLatin1Char('\n'));
}

QString profileDisplayName(const QString& id)
{
    return EngineProfileResolver::resolve(id).name;
}

} // namespace

EngineCheckDialog::EngineCheckDialog(const AppConfig& config, QWidget* parent)
    : QDialog(parent), m_config(config) {
    setObjectName(QStringLiteral("engineCheckDialog"));
    setWindowTitle(QStringLiteral("引擎自检"));
    setMinimumSize(780, 560);
    resize(880, 660);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("编译引擎自检"), this);
    title->setObjectName(QStringLiteral("engineCheckTitle"));
    layout->addWidget(title);

    m_engineLine = new QLabel(this);
    m_engineLine->setObjectName(QStringLiteral("engineCheckProfile"));
    m_engineLine->setWordWrap(true);
    layout->addWidget(m_engineLine);

    m_headline = new QLabel(QStringLiteral("正在检查…"), this);
    m_headline->setObjectName(QStringLiteral("engineCheckHeadline"));
    m_headline->setWordWrap(true);
    layout->addWidget(m_headline);

    m_table = new QTableWidget(0, 3, this);
    m_table->setObjectName(QStringLiteral("engineCheckTable"));
    m_table->setHorizontalHeaderLabels(
        {QStringLiteral("检查项"), QStringLiteral("状态"), QStringLiteral("说明与建议")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->setWordWrap(true);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(m_table, 1);

    m_statusLine = new QLabel(this);
    m_statusLine->setObjectName(QStringLiteral("engineCheckStatus"));
    m_statusLine->setWordWrap(true);
    layout->addWidget(m_statusLine);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* recheck = new QPushButton(QStringLiteral("重新检测"), this);
    recheck->setObjectName(QStringLiteral("engineCheckRecheckButton"));
    connect(recheck, &QPushButton::clicked, this, &EngineCheckDialog::runCheck);
    buttons->addWidget(recheck);

    m_fixButton = new QPushButton(QStringLiteral("一键修复"), this);
    m_fixButton->setObjectName(QStringLiteral("engineCheckFixButton"));
    m_fixButton->setToolTip(QStringLiteral("创建缓存目录、改用用户目录缓存、关闭不可用的离线模式"));
    connect(m_fixButton, &QPushButton::clicked, this, &EngineCheckDialog::applyFixes);
    buttons->addWidget(m_fixButton);

    m_switchButton = new QPushButton(QStringLiteral("改用本机引擎"), this);
    m_switchButton->setObjectName(QStringLiteral("engineCheckSwitchButton"));
    m_switchButton->setToolTip(QStringLiteral("切换到本机已安装的 TeX Live / MiKTeX"));
    m_switchButton->setEnabled(false);
    connect(m_switchButton, &QPushButton::clicked, this, &EngineCheckDialog::useDetectedEngine);
    buttons->addWidget(m_switchButton);

    m_downloadButton = new QPushButton(QStringLiteral("预下载宏包…"), this);
    m_downloadButton->setObjectName(QStringLiteral("engineCheckDownloadButton"));
    m_downloadButton->setToolTip(QStringLiteral("编译一篇最小文档，把首次编译的宏包下载提前完成"));
    connect(m_downloadButton, &QPushButton::clicked, this, &EngineCheckDialog::predownloadBundle);
    buttons->addWidget(m_downloadButton);

    buttons->addStretch(1);
    auto* settingsButton = new QPushButton(QStringLiteral("打开引擎设置"), this);
    settingsButton->setObjectName(QStringLiteral("engineCheckSettingsButton"));
    connect(settingsButton, &QPushButton::clicked, this, [this]() {
        m_openSettingsRequested = true;
        accept();
    });
    buttons->addWidget(settingsButton);

    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    close->setObjectName(QStringLiteral("engineCheckCloseButton"));
    close->setDefault(true);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    runCheck();
}

void EngineCheckDialog::detectAlternatives()
{
    if (m_detectedOnce) return;
    m_detectedOnce = true;
    // 只跑一次：每次 --version 都要起进程，重复探测会让「重新检测」变慢。
    m_detected = EngineProfileResolver::detectInstalledEngines(1800);
}

const InstalledEngine* EngineCheckDialog::alternativeForCurrent() const
{
    const QString current = m_config.engineProfile.isEmpty() ? QStringLiteral("tectonic")
                                                             : m_config.engineProfile;
    // 优先推荐另一个档案；同档案的另一个安装路径也算备选（例如便携包 tectonic 缺失）。
    for (const InstalledEngine& engine : m_detected) {
        if (engine.profileId != current) return &engine;
    }
    for (const InstalledEngine& engine : m_detected) {
        if (engine.profileId == current
            && QFileInfo(engine.path) != QFileInfo(m_facts.enginePath)) {
            return &engine;
        }
    }
    return nullptr;
}

void EngineCheckDialog::runCheck()
{
    if (m_busy) return;
    m_busy = true;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_statusLine->setText(QStringLiteral("正在检测引擎、宏包与网络…"));

    detectAlternatives();

    const QString profile = m_config.engineProfile.isEmpty() ? QStringLiteral("tectonic")
                                                             : m_config.engineProfile;
    EngineCheckInput input;
    input.engineProfile = profile;
    input.enginePath = m_config.enginePath;
    input.tectonicPath = m_config.tectonicPath;
    input.cacheDir = m_config.bundleCacheDir;
    input.mirrorUrl = m_config.bundleMirrorUrl;
    input.offline = m_config.bundleOffline;
    input.outputDir = m_outputDir;
    input.checkVersion = true;
    input.checkNetwork = !m_config.bundleOffline && profile == QStringLiteral("tectonic");
    m_facts = gatherEngineFacts(input);

    // 配置为空时，把实际生效的默认缓存目录显示出来，用户才知道问题出在哪。
    if (m_config.bundleCacheDir.trimmed().isEmpty()) {
        m_facts.cacheConfigured = false;
    }

    if (const InstalledEngine* alt = alternativeForCurrent()) {
        m_facts.hasAlternative = true;
        m_facts.alternativeProfile = alt->profileId;
        m_facts.alternativePath = alt->path;
        m_facts.alternativeName = alt->displayName();
    }

    const EngineCheckReport report = evaluateEngine(m_facts);
    m_busy = false;
    refreshTable(report);
    QApplication::restoreOverrideCursor();
}

void EngineCheckDialog::refreshTable(const EngineCheckReport& report)
{
    m_table->setRowCount(report.items.size());
    for (int row = 0; row < report.items.size(); ++row) {
        const EngineCheckItem& item = report.items.at(row);
        auto* nameItem = new QTableWidgetItem(item.title);
        auto* levelItem = new QTableWidgetItem(levelText(item.level));
        QString detail = item.detail;
        if (!item.advice.isEmpty()) detail += QStringLiteral("\n") + item.advice;
        auto* detailItem = new QTableWidgetItem(detail);

        nameItem->setFlags(Qt::ItemIsEnabled);
        levelItem->setFlags(Qt::ItemIsEnabled);
        detailItem->setFlags(Qt::ItemIsEnabled);
        levelItem->setForeground(levelColor(item.level));
        detailItem->setForeground(QColor(QStringLiteral("#334155")));
        QFont bold = nameItem->font();
        bold.setBold(true);
        nameItem->setFont(bold);

        detailItem->setToolTip(detail);
        m_table->setItem(row, 0, nameItem);
        m_table->setItem(row, 1, levelItem);
        m_table->setItem(row, 2, detailItem);
        // 固定行高：resizeRowsToContents 在窗口尚未完成布局时会把首行撑成一大块。
        m_table->setRowHeight(row, 56);
    }
    m_table->setCurrentCell(-1, -1);

    m_headline->setText(report.headline());
    m_headline->setProperty("engineBlocking", report.hasBlocking());
    m_headline->style()->unpolish(m_headline);
    m_headline->style()->polish(m_headline);

    const QString profile = m_facts.profile.isEmpty() ? QStringLiteral("tectonic")
                                                      : m_facts.profile;
    QString engineText = QStringLiteral("当前引擎：%1").arg(profileDisplayName(profile));
    if (!m_facts.distribution.isEmpty()) {
        engineText += QStringLiteral("（%1）").arg(m_facts.distribution);
    }
    if (m_facts.hasAlternative) {
        engineText += QStringLiteral("　·　检测到本机：%1").arg(m_facts.alternativeName);
    }
    m_engineLine->setText(engineText);

    const bool tectonic = profile == QStringLiteral("tectonic");
    const bool hasBundle = m_facts.cacheHasBundle;
    m_downloadButton->setVisible(tectonic);
    m_downloadButton->setEnabled(tectonic && m_facts.binaryFound && !hasBundle && !m_busy);
    m_downloadButton->setToolTip(
        hasBundle ? QStringLiteral("本地已有宏包缓存，无需下载")
                  : QStringLiteral("编译一篇最小文档，把首次编译的宏包下载提前完成"));
    m_fixButton->setEnabled(!m_busy);
    m_switchButton->setEnabled(!m_busy && m_facts.hasAlternative);
    m_switchButton->setToolTip(
        m_facts.hasAlternative
            ? QStringLiteral("切换到 %1").arg(m_facts.alternativeName)
            : QStringLiteral("未检测到其他可用的本机 TeX 引擎"));

    if (tectonic) {
        m_statusLine->setText(
            QStringLiteral("引擎：%1　缓存目录：%2")
                .arg(m_facts.binaryFound ? QDir::toNativeSeparators(m_facts.enginePath)
                                         : QStringLiteral("未找到"),
                     QDir::toNativeSeparators(m_facts.cacheDir)));
    } else {
        m_statusLine->setText(
            QStringLiteral("引擎：%1　输出目录：%2")
                .arg(m_facts.binaryFound ? QDir::toNativeSeparators(m_facts.enginePath)
                                         : QStringLiteral("未找到"),
                     m_outputDir.isEmpty() ? QStringLiteral("（编译时确定）")
                                           : QDir::toNativeSeparators(m_outputDir)));
    }
}

void EngineCheckDialog::useDetectedEngine()
{
    const InstalledEngine* alt = alternativeForCurrent();
    if (!alt) {
        QMessageBox::information(this, QStringLiteral("没有可切换的引擎"),
                                 QStringLiteral("未检测到其他可用的本机 TeX 引擎。"));
        return;
    }
    m_config.engineProfile = alt->profileId;
    m_config.enginePath = alt->path;
    if (alt->profileId == QStringLiteral("tectonic")) {
        m_config.tectonicPath = alt->path;
    }
    // 切到 XeLaTeX 后「仅本地缓存」与宏包镜像都不再适用，顺手关掉，避免下次误判。
    if (alt->profileId != QStringLiteral("tectonic")) m_config.bundleOffline = false;
    m_config.save();
    m_modified = true;
    m_detectedOnce = false;   // 档案变了，备选列表要重算
    runCheck();
}

void EngineCheckDialog::applyFixes()
{
    const EngineCheckReport report = evaluateEngine(m_facts);
    QStringList done;
    QStringList manual;

    for (const EngineCheckItem& item : report.items) {
        if (item.fix == QStringLiteral("create-cache")) {
            if (QDir().mkpath(m_facts.cacheDir)) {
                done << QStringLiteral("已创建缓存目录");
            } else {
                manual << QStringLiteral("缓存目录创建失败：%1")
                              .arg(QDir::toNativeSeparators(m_facts.cacheDir));
            }
        } else if (item.fix == QStringLiteral("use-default-cache")) {
            m_config.bundleCacheDir = apppaths::defaultBundleCacheDir();
            if (QDir().mkpath(m_config.bundleCacheDir)) {
                done << QStringLiteral("已改用用户目录缓存");
            } else {
                manual << QStringLiteral("用户目录缓存也无法创建");
            }
            m_modified = true;
        } else if (item.fix == QStringLiteral("disable-offline")) {
            m_config.bundleOffline = false;
            done << QStringLiteral("已关闭「仅使用本地缓存」");
            m_modified = true;
        } else if (item.fix == QStringLiteral("use-detected-engine")) {
            if (const InstalledEngine* alt = alternativeForCurrent()) {
                m_config.engineProfile = alt->profileId;
                m_config.enginePath = alt->path;
                if (alt->profileId == QStringLiteral("tectonic")) {
                    m_config.tectonicPath = alt->path;
                }
                if (alt->profileId != QStringLiteral("tectonic")) m_config.bundleOffline = false;
                done << QStringLiteral("已改用 %1").arg(alt->displayName());
                m_modified = true;
                m_detectedOnce = false;
            } else {
                manual << QStringLiteral("%1：%2").arg(item.title, item.advice);
            }
        } else if (item.fix == QStringLiteral("open-settings")) {
            manual << QStringLiteral("%1：%2").arg(item.title, item.advice);
        }
    }

    if (m_modified) m_config.save();
    if (done.isEmpty() && manual.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("无需修复"),
                                 QStringLiteral("当前没有可自动处理的问题。"));
        return;
    }
    if (!done.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("已修复"),
                                 done.join(QLatin1Char('\n')));
    }
    if (!manual.isEmpty()) {
        QMessageBox::information(
            this, QStringLiteral("仍需人工处理"),
            manual.join(QStringLiteral("\n\n"))
                + QStringLiteral("\n\n可点击「打开引擎设置」修改路径或镜像。"));
    }
    runCheck();
}

void EngineCheckDialog::predownloadBundle()
{
    if (m_busy) return;
    if (m_facts.profile != QStringLiteral("tectonic")) {
        QMessageBox::information(
            this, QStringLiteral("无需预下载"),
            QStringLiteral("本机 XeLaTeX 的宏包由发行版自己管理，"
                           "不需要 Tectonic 的宏包缓存。"));
        return;
    }
    if (!m_facts.binaryFound) {
        QMessageBox::warning(this, QStringLiteral("无法下载"),
                             QStringLiteral("还没有找到 tectonic 可执行文件，请先修复引擎路径。"));
        return;
    }

    QTemporaryDir temp;
    if (!temp.isValid()) {
        QMessageBox::warning(this, QStringLiteral("无法下载"),
                             QStringLiteral("无法创建临时目录。"));
        return;
    }
    const QString texPath = temp.filePath(QStringLiteral("main.tex"));
    QFile tex(texPath);
    if (!tex.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, QStringLiteral("无法下载"), tex.errorString());
        return;
    }
    tex.write("\\documentclass{article}\n\\begin{document}\nThesium bundle warm-up.\n"
              "\\end{document}\n");
    tex.close();

    CompileService service;
    service.setTectonicPath(m_facts.enginePath);
    CompileOptions options;
    options.cacheDir = m_config.bundleCacheDir;
    options.bundleUrl = m_config.bundleMirrorUrl;
    options.offline = false;   // 预下载的目的就是联网取宏包
    service.setOptions(options);

    auto cancel = std::make_shared<std::atomic_bool>(false);
    service.setCancelFlag(cancel);

    QProgressDialog progress(QStringLiteral("准备下载宏包…"), QStringLiteral("取消"),
                             0, 100, this);
    progress.setObjectName(QStringLiteral("engineCheckDownloadProgress"));
    progress.setWindowTitle(QStringLiteral("预下载宏包"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.show();

    service.setProgressCallback([&progress](const CompileProgress& p) {
        QMetaObject::invokeMethod(
            &progress,
            [&progress, p]() {
                QString text = p.stage;
                if (!p.detail.isEmpty()) text += QStringLiteral("\n") + p.detail;
                progress.setLabelText(text);
                if (p.percent >= 0) progress.setValue(p.percent);
            },
            Qt::QueuedConnection);
    });
    connect(&progress, &QProgressDialog::canceled, this, [cancel, &progress]() {
        cancel->store(true);
        progress.setLabelText(QStringLiteral("正在取消…（引擎会在当前步骤结束后退出）"));
    });

    m_busy = true;
    const QString outDir = temp.path();
    QFutureWatcher<CompileResult> watcher;
    QEventLoop loop;
    connect(&watcher, &QFutureWatcher<CompileResult>::finished, &loop, &QEventLoop::quit);
    watcher.setFuture(QtConcurrent::run([&service, texPath, outDir, cancel]() {
        return service.compile(texPath, outDir, false, 3600000);
    }));
    loop.exec();
    const CompileResult result = watcher.result();
    m_busy = false;
    progress.close();

    if (result.ok) {
        QMessageBox::information(this, QStringLiteral("宏包已就绪"),
                                 QStringLiteral("宏包缓存已下载完成，之后可离线编译。"));
        runCheck();
        return;
    }
    if (result.cancelled) {
        m_statusLine->setText(QStringLiteral("已取消下载；已下载的部分会保留。"));
        runCheck();
        return;
    }
    QMessageBox::warning(
        this, QStringLiteral("下载未完成"),
        QStringLiteral("引擎返回失败。最后几行日志：\n\n%1").arg(tail(result.log)));
    runCheck();
}

} // namespace paper
