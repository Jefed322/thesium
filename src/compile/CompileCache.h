#pragma once

#include <QString>
#include <QStringList>

namespace paper {

/**
 * 编译产物缓存：键 = sha256(source + bib + preamble 配置 + 引擎版本)。
 * 命中时把缓存的 PDF/SyncTeX/log 复制到目标会话工作目录，避免重复编译。
 * 不缓存源码本身；源码唯一真相仍在 DocumentModel。
 */
class CompileCache {
public:
    explicit CompileCache(const QString& rootDir = QString());

    void setRootDir(const QString& dir) { m_rootDir = dir; }
    QString rootDir() const { return m_rootDir; }

    static QString key(const QString& source, const QString& bibText,
                       const QString& preambleConfig, const QString& engineVersion);

    /** 命中后把产物复制到 targetDir，返回是否成功。 */
    bool restore(const QString& cacheKey, const QString& targetDir,
                 const QString& baseName = QStringLiteral("main"));
    /** 编译成功后把产物存入缓存。 */
    bool store(const QString& cacheKey, const QString& sourceDir,
               const QString& baseName = QStringLiteral("main"));

    /** LRU 清理：超过 maxBytes 时按最后访问时间删除最旧目录。 */
    void enforceQuota(qint64 maxBytes = 200LL * 1024 * 1024);

private:
    QString entryDir(const QString& cacheKey) const;
    QString m_rootDir;
};

} // namespace paper
