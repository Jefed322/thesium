#include "LibraryManager.h"

#include <QDir>
#include <QFileInfo>

namespace PaperStudio::Bib {

LibraryManager::LibraryManager(QString globalBibPath, QString globalCachePath)
    : m_globalBibPath(std::move(globalBibPath)),
      m_globalCachePath(globalCachePath.isEmpty()
                            ? QFileInfo(m_globalBibPath).absoluteDir()
                                  .absoluteFilePath(QStringLiteral("search-cache.json"))
                            : std::move(globalCachePath)) {}

void LibraryManager::setProjectFile(const QString& texPath) {
    if (texPath.isEmpty()) {
        m_projectDir.clear();
        return;
    }
    const QFileInfo fi(texPath);
    m_projectDir = fi.exists() ? fi.absoluteDir().absolutePath()
                               : QFileInfo(fi.absoluteFilePath()).absoluteDir().absolutePath();
}

QString LibraryManager::globalCachePath(const QString& globalBibPath) {
    return QFileInfo(globalBibPath).absoluteDir()
        .absoluteFilePath(QStringLiteral("search-cache.json"));
}

QString LibraryManager::projectBibPath(const QString& projectDir) {
    return QDir(projectDir).absoluteFilePath(
        QStringLiteral(".paperstudio/library.bib"));
}

QString LibraryManager::projectCachePath(const QString& projectDir) {
    return QDir(projectDir).absoluteFilePath(
        QStringLiteral(".paperstudio/search-cache.json"));
}

LibraryScope LibraryManager::activeScope() const {
    LibraryScope scope;
    if (m_mode == Mode::Project && !m_projectDir.isEmpty()) {
        scope.projectDir = m_projectDir;
        scope.bibPath = projectBibPath(m_projectDir);
        scope.cachePath = projectCachePath(m_projectDir);
        scope.label = QStringLiteral("项目库 · ") + QDir(m_projectDir).dirName();
    } else {
        scope.bibPath = m_globalBibPath;
        scope.cachePath = m_globalCachePath;
        scope.label = QStringLiteral("全局库");
    }
    scope.metaPath = QFileInfo(scope.bibPath).absoluteDir().absoluteFilePath(
        QFileInfo(scope.bibPath).baseName() + QStringLiteral(".paper-meta.json"));
    return scope;
}

} // namespace PaperStudio::Bib
