#pragma once

#include "CslStyleRepository.h"

#include <QJsonArray>
#include <QObject>
#include <QProcess>
#include <QScopedPointer>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <utility>

#ifdef PAPERSTUDIO_ENABLE_QJSENGINE
#include <QJSEngine>
#endif

namespace PaperStudio::Bib::csl {

/** 一次渲染的输出。citationKeys 与 citations 顺序一致，供 bbl 生成器使用。 */
struct CslRenderResult {
    QStringList citationLabels;
    QString bibliographyBbl;
    QStringList issues;
    bool ok = false;
    QString error;
    QStringList citationKeys;
};

/**
 * CSL 渲染引擎。默认后端为独立进程 pandoc --citeproc（GPL 工具只以独立进程调用）。
 * 不下载、不分发 citeproc-js；可选 QJSEngine 后端需编译宏且外部提供脚本路径。
 */
class CslEngine : public QObject {
    Q_OBJECT

public:
    struct RenderRequest {
        QJsonArray items;                 // CSL-JSON 条目数组
        QJsonArray citations;             // 引用分组数组（字符串 id 或 {id/items} 对象）
        QString styleId = QStringLiteral("gbt7714-2015-numeric");
        QString locale = QStringLiteral("en-US");
        QString cslFilePath;              // 可选：覆盖样式的外部 .csl 路径

        bool valid(QString* reason = nullptr) const;
    };

    enum class Backend {
        Pandoc,
        JsEngine
    };

    explicit CslEngine(QObject* parent = nullptr);
    explicit CslEngine(const QString& pandocPath, QObject* parent = nullptr);
    ~CslEngine() override;

    void setPandocPath(const QString& path) { m_pandocPath = path; }
    QString pandocPath() const { return m_pandocPath; }
    void setBackend(Backend backend) { m_backend = backend; }
    Backend backend() const { return m_backend; }
    void setJsScriptPath(const QString& path) { m_jsScriptPath = path; }
    QString jsScriptPath() const { return m_jsScriptPath; }

    /** 为样式绑定外部 .csl 文件；不随源码分发任何 citeproc 实现。 */
    bool setStyleCslPath(const QString& id, const QString& path);

    /** 校验并激活样式；未知 id 返回 false 并发出 styleLoaded(id, false)。 */
    bool loadStyle(const QString& id, QString* error = nullptr);
    QString currentStyleId() const { return m_currentStyleId; }
    QStringList availableStyles() const;
    QString lastError() const { return m_lastError; }
    bool isRendering() const { return m_hasPending; }

    CslStyleRepository& styleRepository() { return m_styles; }
    const CslStyleRepository& styleRepository() const { return m_styles; }

    /** 异步渲染；结果通过 renderFinished 信号返回，任何失败都返回结果而不会崩溃。 */
    void renderAsync(const RenderRequest& request);

    static bool isPandocAvailable(const QString& path, int timeoutMs = 2000);

signals:
    void styleLoaded(const QString& id, bool ok);
    void renderFinished(const CslRenderResult& result);

private slots:
    void onPandocFinished(int exitCode, QProcess::ExitStatus status);
    void onPandocError(QProcess::ProcessError error);

private:
    void fail(const QString& message, const QStringList& issues = QStringList());
    QString resolvePandoc() const;
    QString resolveCslPath(const RenderRequest& request) const;
    void cleanupPending();

    CslStyleRepository m_styles;
    QProcess m_process;
    QScopedPointer<QTemporaryDir> m_tempDir;
    QString m_pandocPath;
    QString m_jsScriptPath;
    QString m_currentStyleId;
    QString m_lastError;
    RenderRequest m_pendingRequest;
    QStringList m_pendingKeys;
    Backend m_backend = Backend::Pandoc;
    bool m_hasPending = false;
};

/** 可选后端：没有 PAPERSTUDIO_ENABLE_QJSENGINE 时为空实现。 */
class CslJsBackend {
public:
    explicit CslJsBackend(QString scriptPath = QString()) : m_scriptPath(std::move(scriptPath)) {}

    void setScriptPath(const QString& path) { m_scriptPath = path; }
    QString scriptPath() const { return m_scriptPath; }
    bool available() const;
    CslRenderResult render(const CslEngine::RenderRequest& request);
    QString lastError() const { return m_lastError; }

private:
#ifdef PAPERSTUDIO_ENABLE_QJSENGINE
    bool initialize();
    QJSEngine m_engine;
    bool m_initialized = false;
#endif
    QString m_scriptPath;
    mutable QString m_lastError;
};

} // namespace PaperStudio::Bib::csl
