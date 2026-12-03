#include "CslEngine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QTimer>

#ifdef PAPERSTUDIO_ENABLE_QJSENGINE
#include <QJSValue>
#endif

namespace PaperStudio::Bib::csl {

namespace {

constexpr const char* kSeparator = "CSL_BIB_SEPARATOR_9F3A";

QStringList idsOf(const QJsonValue& value) {
    QStringList ids;
    if (value.isString()) {
        const QString id = value.toString();
        if (!id.isEmpty()) ids << id;
        return ids;
    }
    if (!value.isObject()) return ids;
    const QJsonObject object = value.toObject();
    const QString id = !object.value(QStringLiteral("id")).toString().isEmpty()
                           ? object.value(QStringLiteral("id")).toString()
                           : object.value(QStringLiteral("citationId")).toString();
    if (!id.isEmpty()) ids << id;
    const QJsonArray items = object.value(QStringLiteral("items")).toArray();
    for (const QJsonValue& item : items) {
        if (item.isString()) {
            if (!item.toString().isEmpty()) ids << item.toString();
        } else if (item.isObject()) {
            const QString itemId = item.toObject().value(QStringLiteral("id")).toString();
            if (!itemId.isEmpty()) ids << itemId;
        }
    }
    return ids;
}

struct CitationPlan {
    QStringList keys;
    QString markdown;
};

CitationPlan buildCitationPlan(const QJsonArray& citations) {
    CitationPlan plan;
    QStringList groups;
    for (const QJsonValue& value : citations) {
        const QStringList ids = idsOf(value);
        if (ids.isEmpty()) continue;
        plan.keys << ids;
        QStringList refs;
        for (const QString& id : ids) refs << QStringLiteral("@") + id;
        groups << QStringLiteral("[") + refs.join(QStringLiteral("; ")) + QStringLiteral("]");
    }
    plan.markdown = groups.join(QStringLiteral(" "));
    return plan;
}

QString processErrorText(QProcess::ProcessError error) {
    switch (error) {
    case QProcess::FailedToStart:
        return QStringLiteral("pandoc failed to start.");
    case QProcess::Crashed:
        return QStringLiteral("pandoc crashed.");
    case QProcess::Timedout:
        return QStringLiteral("pandoc timed out.");
    case QProcess::WriteError:
        return QStringLiteral("pandoc input write error.");
    case QProcess::ReadError:
        return QStringLiteral("pandoc output read error.");
    case QProcess::UnknownError:
        break;
    }
    return QStringLiteral("pandoc process error.");
}

} // namespace

bool CslEngine::RenderRequest::valid(QString* reason) const {
    if (items.isEmpty()) {
        if (reason) *reason = QStringLiteral("No CSL-JSON bibliography items were provided.");
        return false;
    }
    if (styleId.trimmed().isEmpty()) {
        if (reason) *reason = QStringLiteral("A CSL style id is required.");
        return false;
    }
    return true;
}

CslEngine::CslEngine(QObject* parent) : QObject(parent) {
    connect(&m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &CslEngine::onPandocFinished);
    connect(&m_process, &QProcess::errorOccurred, this, &CslEngine::onPandocError);
}

CslEngine::CslEngine(const QString& pandocPath, QObject* parent) : CslEngine(parent) {
    m_pandocPath = pandocPath;
}

CslEngine::~CslEngine() {
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

bool CslEngine::loadStyle(const QString& id, QString* error) {
    if (!m_styles.contains(id)) {
        m_lastError = QStringLiteral("Unknown CSL style id: ") + id;
        if (error) *error = m_lastError;
        emit styleLoaded(id, false);
        return false;
    }
    m_currentStyleId = id;
    m_lastError.clear();
    emit styleLoaded(id, true);
    return true;
}

QStringList CslEngine::availableStyles() const {
    return m_styles.ids();
}

bool CslEngine::setStyleCslPath(const QString& id, const QString& path) {
    if (!m_styles.contains(id)) {
        m_lastError = QStringLiteral("Unknown CSL style id: ") + id;
        return false;
    }
    CslStyle style = m_styles.style(id);
    style.cslPath = path;
    return m_styles.registerStyle(style);
}

QString CslEngine::resolvePandoc() const {
    QString path = m_pandocPath.trimmed();
    if (path.isEmpty()) path = QStandardPaths::findExecutable(QStringLiteral("pandoc"));
    if (path.isEmpty()) return QString();
    return QFileInfo(path).exists() ? path : QString();
}

QString CslEngine::resolveCslPath(const RenderRequest& request) const {
    if (!request.cslFilePath.isEmpty() && QFileInfo::exists(request.cslFilePath)) {
        return request.cslFilePath;
    }
    const QString registered = m_styles.cslPath(request.styleId);
    return registered.isEmpty() ? QString() : registered;
}

bool CslEngine::isPandocAvailable(const QString& path, int timeoutMs) {
    QString executable = path.trimmed();
    if (executable.isEmpty()) executable = QStandardPaths::findExecutable(QStringLiteral("pandoc"));
    if (executable.isEmpty() || !QFileInfo::exists(executable)) return false;

    QProcess process;
    process.setProgram(executable);
    process.setArguments(QStringList{QStringLiteral("--version")});
    process.start();
    if (!process.waitForStarted(timeoutMs)) return false;
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(timeoutMs);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

void CslEngine::fail(const QString& message, const QStringList& issues) {
    m_lastError = message;
    if (!m_hasPending) return;
    m_hasPending = false;
    CslRenderResult result;
    result.ok = false;
    result.error = message;
    result.issues = issues;
    result.citationKeys = m_pendingKeys;
    emit renderFinished(result);
}

void CslEngine::cleanupPending() {
    m_tempDir.reset();
    m_pendingRequest = RenderRequest();
    m_pendingKeys.clear();
}

void CslEngine::renderAsync(const RenderRequest& request) {
    if (m_hasPending) {
        // Keep the original pending state; only report the conflict.
        CslRenderResult result;
        result.error = QStringLiteral("A CSL render is already running.");
        result.issues << result.error;
        m_lastError = result.error;
        emit renderFinished(result);
        return;
    }
    m_hasPending = true;
    m_pendingRequest = request;
    const CitationPlan plan = buildCitationPlan(request.citations);
    m_pendingKeys = plan.keys;

    QString reason;
    if (!request.valid(&reason)) {
        fail(reason);
        cleanupPending();
        return;
    }

    QString styleError;
    if (!loadStyle(request.styleId, &styleError)) {
        fail(styleError);
        cleanupPending();
        return;
    }

    if (m_backend == Backend::JsEngine) {
        QTimer::singleShot(0, this, [this, request]() {
            CslJsBackend js(m_jsScriptPath);
            const CslRenderResult result = js.render(request);
            if (!result.ok) m_lastError = result.error;
            m_hasPending = false;
            emit renderFinished(result);
            cleanupPending();
        });
        return;
    }

    const QString pandoc = resolvePandoc();
    if (pandoc.isEmpty()) {
        fail(QStringLiteral("pandoc --citeproc is not available. Install pandoc or set an explicit path."));
        cleanupPending();
        return;
    }

    m_tempDir.reset(new QTemporaryDir());
    if (!m_tempDir->isValid()) {
        fail(QStringLiteral("Cannot create temporary directory for CSL rendering."));
        cleanupPending();
        return;
    }

    QString bibliographyPath = m_tempDir->filePath(QStringLiteral("items.json"));
    bibliographyPath.replace(QChar('\\'), QChar('/'));
    QFile bibliography(bibliographyPath);
    if (!bibliography.open(QIODevice::WriteOnly) ||
        bibliography.write(QJsonDocument(request.items).toJson()) < 0) {
        fail(QStringLiteral("Cannot write temporary CSL-JSON bibliography."));
        cleanupPending();
        return;
    }
    bibliography.close();

    QStringList markdown;
    markdown << QStringLiteral("---");
    markdown << QStringLiteral("bibliography: \"") + bibliographyPath + QStringLiteral("\"");
    if (plan.markdown.isEmpty()) markdown << QStringLiteral("nocite: \"@*\"");
    markdown << QStringLiteral("---");
    markdown << QString();
    if (!plan.markdown.isEmpty()) markdown << plan.markdown;
    markdown << QString();
    markdown << QString::fromLatin1(kSeparator);
    markdown << QString();

    const QString documentPath = m_tempDir->filePath(QStringLiteral("document.md"));
    QFile document(documentPath);
    if (!document.open(QIODevice::WriteOnly) ||
        document.write(markdown.join('\n').toUtf8()) < 0) {
        fail(QStringLiteral("Cannot write temporary CSL markdown document."));
        cleanupPending();
        return;
    }
    document.close();

    QStringList args;
    args << QStringLiteral("--citeproc")
         << QStringLiteral("--from=markdown")
         << QStringLiteral("--to=plain")
         << QStringLiteral("--wrap=none")
         << QStringLiteral("-M")
         << QStringLiteral("lang=") + request.locale;
    const QString cslPath = resolveCslPath(request);
    if (!cslPath.isEmpty()) args << QStringLiteral("--csl=") + cslPath;
    args << documentPath;

    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    m_process.setProgram(pandoc);
    m_process.setArguments(args);
    m_process.start();
}

void CslEngine::onPandocError(QProcess::ProcessError error) {
    if (!m_hasPending) return;
    fail(processErrorText(error));
    cleanupPending();
}

void CslEngine::onPandocFinished(int exitCode, QProcess::ExitStatus status) {
    if (!m_hasPending) return;
    const QString output = QString::fromUtf8(m_process.readAllStandardOutput());
    const QString diagnostic = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
    if (status != QProcess::NormalExit || exitCode != 0) {
        const QString detail = diagnostic.isEmpty() ? QStringLiteral("no diagnostic") : diagnostic;
        fail(QStringLiteral("pandoc --citeproc failed (exit %1): %2").arg(exitCode).arg(detail));
        cleanupPending();
        return;
    }

    const QString separator = QString::fromLatin1(kSeparator);
    const int marker = output.indexOf(separator);
    CslRenderResult result;
    result.ok = true;
    result.citationKeys = m_pendingKeys;
    const QString citationPart = marker < 0 ? output : output.left(marker);
    const QString bibliographyPart = marker < 0 ? QString() : output.mid(marker + separator.size());
    for (const QString& line : citationPart.split('\n')) {
        const QString value = line.trimmed();
        if (!value.isEmpty()) result.citationLabels << value;
    }
    result.bibliographyBbl = bibliographyPart.trimmed();
    if (marker < 0) {
        result.issues << QStringLiteral("pandoc output did not contain the bibliography separator.");
    }
    m_lastError.clear();
    m_hasPending = false;
    emit renderFinished(result);
    cleanupPending();
}

// ---- Optional QJSEngine backend -------------------------------------------------

#ifdef PAPERSTUDIO_ENABLE_QJSENGINE

bool CslJsBackend::initialize() {
    if (m_initialized) return true;
    if (m_scriptPath.isEmpty()) {
        m_lastError = QStringLiteral("citeproc.js path is not configured; the script must be supplied externally.");
        return false;
    }
    QFile file(m_scriptPath);
    if (!file.open(QIODevice::ReadOnly)) {
        m_lastError = QStringLiteral("Cannot open citeproc.js: ") + m_scriptPath;
        return false;
    }
    const QString script = QString::fromUtf8(file.readAll());
    file.close();
    const QJSValue evaluated = m_engine.evaluate(script, m_scriptPath);
    if (evaluated.isError()) {
        m_lastError = QStringLiteral("citeproc.js evaluation failed: ") + evaluated.toString();
        return false;
    }
    m_initialized = true;
    return true;
}

bool CslJsBackend::available() const {
    return const_cast<CslJsBackend*>(this)->initialize();
}

CslRenderResult CslJsBackend::render(const CslEngine::RenderRequest& request) {
    CslRenderResult result;
    result.citationKeys = buildCitationPlan(request.citations).keys;
    if (!available()) {
        result.error = m_lastError;
        return result;
    }
    const QJSValue renderFunction = m_engine.globalObject().property(QStringLiteral("renderCSL"));
    if (!renderFunction.isCallable()) {
        result.error = QStringLiteral("citeproc.js does not expose renderCSL(JSON string).");
        return result;
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("items"), request.items);
    payload.insert(QStringLiteral("citations"), request.citations);
    payload.insert(QStringLiteral("style"), request.styleId);
    payload.insert(QStringLiteral("locale"), request.locale);
    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QJSValue out = renderFunction.call(QJSValueList() << QJSValue(QString::fromUtf8(json)));
    if (out.isError()) {
        result.error = QStringLiteral("citeproc.js renderCSL failed: ") + out.toString();
        return result;
    }
    const QJsonObject parsed = QJsonDocument::fromJson(out.toString().toUtf8()).object();
    for (const QJsonValue& value : parsed.value(QStringLiteral("citationLabels")).toArray()) {
        result.citationLabels << value.toString();
    }
    result.bibliographyBbl = parsed.value(QStringLiteral("bibliography")).toString();
    for (const QJsonValue& value : parsed.value(QStringLiteral("issues")).toArray()) {
        result.issues << value.toString();
    }
    result.ok = true;
    return result;
}

#else

bool CslJsBackend::available() const {
    m_lastError = QStringLiteral("QJSEngine backend requires PAPERSTUDIO_ENABLE_QJSENGINE and an external citeproc.js path.");
    return false;
}

CslRenderResult CslJsBackend::render(const CslEngine::RenderRequest& request) {
    CslRenderResult result;
    result.citationKeys = buildCitationPlan(request.citations).keys;
    available();
    result.error = m_lastError;
    result.issues << result.error;
    return result;
}

#endif

} // namespace PaperStudio::Bib::csl
