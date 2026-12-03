#include "CompileCache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QVector>

#include <algorithm>

namespace paper {

namespace {
const QStringList kArtifactSuffixes = {
    QStringLiteral(".pdf"), QStringLiteral(".synctex.gz"), QStringLiteral(".log")
};
}

CompileCache::CompileCache(const QString& rootDir) {
    m_rootDir = rootDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
          QStringLiteral("/paperstudio/compile-cache")
        : rootDir;
}

QString CompileCache::key(const QString& source, const QString& bibText,
                          const QString& preambleConfig, const QString& engineVersion) {
    const QByteArray payload = (source + QStringLiteral("\n@@BIB@@\n") + bibText +
                                QStringLiteral("\n@@PRE@@\n") + preambleConfig +
                                QStringLiteral("\n@@ENGINE@@\n") + engineVersion).toUtf8();
    return QString::fromLatin1(
        QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex());
}

QString CompileCache::entryDir(const QString& cacheKey) const {
    const QString safe = cacheKey.isEmpty() ? QStringLiteral("invalid") : cacheKey;
    return QDir(m_rootDir).absoluteFilePath(safe.left(2) + QLatin1Char('/') + safe);
}

bool CompileCache::restore(const QString& cacheKey, const QString& targetDir,
                           const QString& baseName) {
    if (cacheKey.isEmpty() || targetDir.isEmpty()) return false;
    const QString srcDir = entryDir(cacheKey);
    QDir().mkpath(targetDir);
    bool any = false;
    bool copyFailed = false;
    for (const QString& suffix : kArtifactSuffixes) {
        const QString src = QDir(srcDir).absoluteFilePath(baseName + suffix);
        const QString dst = QDir(targetDir).absoluteFilePath(baseName + suffix);
        if (!QFileInfo::exists(src)) continue;  // 部分产物缺失不应使整个缓存失效
        any = true;
        if (QFileInfo::exists(dst)) QFile::remove(dst);
        if (!QFile::copy(src, dst)) copyFailed = true;
    }
    return any && !copyFailed;
}

bool CompileCache::store(const QString& cacheKey, const QString& sourceDir,
                         const QString& baseName) {
    if (cacheKey.isEmpty() || sourceDir.isEmpty()) return false;
    const QString dstDir = entryDir(cacheKey);
    if (!QDir().mkpath(dstDir)) return false;
    bool any = false;
    for (const QString& suffix : kArtifactSuffixes) {
        const QString src = QDir(sourceDir).absoluteFilePath(baseName + suffix);
        if (!QFileInfo::exists(src)) continue;
        const QString dst = QDir(dstDir).absoluteFilePath(baseName + suffix);
        if (QFileInfo::exists(dst)) QFile::remove(dst);
        if (QFile::copy(src, dst)) any = true;
    }
    return any;
}

void CompileCache::enforceQuota(qint64 maxBytes) {
    QDir root(m_rootDir);
    if (!root.exists()) return;
    struct Entry { QString path; qint64 size; QDateTime modified; };
    QVector<Entry> entries;
    qint64 total = 0;
    for (const QFileInfo& bucket : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        for (const QFileInfo& item :
             QDir(bucket.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            qint64 size = 0;
            for (const QFileInfo& f : QDir(item.absoluteFilePath()).entryInfoList(QDir::Files)) {
                size += f.size();
            }
            total += size;
            Entry entry;
            entry.path = item.absoluteFilePath();
            entry.size = size;
            entry.modified = item.lastModified();
            entries.append(entry);
        }
    }
    if (total <= maxBytes) return;
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return a.modified < b.modified;
    });
    for (const Entry& entry : entries) {
        if (total <= maxBytes) break;
        if (QDir(entry.path).removeRecursively()) total -= entry.size;
    }
}

} // namespace paper
