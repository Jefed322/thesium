#include "DocumentSession.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace paper {
namespace task {

DocumentSession::DocumentSession(int id, const QString& path, const QString& kind)
    : m_id(id),
      m_path(path),
      m_kind(kind.isEmpty() ? detectKind(path) : kind),
      m_model(std::make_unique<paper::DocumentModel>()),
      m_controller(std::make_unique<paper::BiProjectionController>(m_model.get())) {
    m_lastUsedMs = QDateTime::currentMSecsSinceEpoch();
    reload(nullptr);
}

DocumentSession::~DocumentSession() = default;

QString DocumentSession::detectKind(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("docx")) return QStringLiteral("docx");
    return QStringLiteral("tex");
}

QString DocumentSession::minimumSource() {
    return QStringLiteral("\\documentclass{article}\n"
                          "\\begin{document}\n"
                          "\n"
                          "\\end{document}\n");
}

QString DocumentSession::displayName() const {
    const QString name = QFileInfo(m_path).fileName();
    return name.isEmpty() ? QStringLiteral("untitled") : name;
}

bool DocumentSession::setSource(const QString& source) {
    m_model->replaceAll(source);
    m_dirty = true;
    m_lastUsedMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

QString DocumentSession::source() const {
    return m_model->source();
}

bool DocumentSession::reload(QString* error) {
    QString source = minimumSource();
    QFile file(m_path);
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (error) *error = file.errorString();
            return false;
        }
        const QByteArray raw = file.readAll();
        file.close();
        if (!raw.trimmed().isEmpty()) source = QString::fromUtf8(raw);
    }
    m_model->replaceAll(source);
    m_dirty = false;
    m_lastUsedMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool DocumentSession::save(QString* error) {
    if (m_path.isEmpty()) {
        if (error) *error = QStringLiteral("empty document path");
        return false;
    }
    const QFileInfo fileInfo(m_path);
    if (!QDir().mkpath(fileInfo.absolutePath())) {
        if (error) *error = QStringLiteral("cannot create directory: ") + fileInfo.absolutePath();
        return false;
    }
    QSaveFile out(m_path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = out.errorString();
        return false;
    }
    out.write(m_model->source().toUtf8());
    if (!out.commit()) {
        if (error) *error = out.errorString();
        return false;
    }
    m_dirty = false;
    m_lastUsedMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

void DocumentSession::touch() {
    m_lastUsedMs = QDateTime::currentMSecsSinceEpoch();
}

} // namespace task
} // namespace paper
