#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

/** 一个用户主动保存的版本（与崩溃恢复快照分离，不会被自动覆盖）。 */
struct VersionRecord {
    QString id;            // 唯一 id：时间戳 + 序号
    QString filePath;      // 关联文档路径，空 = 未命名
    QString label;         // 用户说明
    QString source;        // 该版本的完整 LaTeX 源码
    qint64 timestampMs = 0;
    int sizeChars = 0;

    // v4.0 版本树元信息
    QStringList parents;                       // 父版本 id；线性 1 个，merge 2 个
    QString branch = QStringLiteral("main");   // 分支名
    bool isMerge = false;                      // 是否为合并提交
    bool isAnchor = false;                     // 裁剪锚点：父内容被保留版本引用，不占 maxKeep 名额
};

/**
 * 版本历史存储：每文档一个目录（路径哈希），index.json 存元信息，
 * 每个版本一份 .tex 内容文件，QSaveFile 原子写入。
 * 默认每文档最多保留 50 个普通版本，超出丢弃最旧；
 * 被其它分支/合并版本引用的父版本会作为锚点保留内容文件。
 */
class VersionStore {
public:
    explicit VersionStore(QString baseDir = {});

    /**
     * 创建一个版本；parentIds 为空时自动以当前分支最新版本为父。
     * 旧签名的 4 参数调用保持兼容（无父、main 分支）。
     */
    VersionRecord create(const QString& filePath, const QString& source,
                         const QString& label, int maxKeep = 50,
                         const QStringList& parentIds = {},
                         const QString& branch = QStringLiteral("main"));

    /** 按时间倒序（最新在前）列出某文档的版本。 */
    QVector<VersionRecord> list(const QString& filePath) const;

    /** 读取指定版本完整内容；找不到返回空 record（id 为空）。 */
    VersionRecord get(const QString& filePath, const QString& id) const;

    bool remove(const QString& filePath, const QString& id) const;

    /** 清空某文档全部版本。 */
    bool clear(const QString& filePath) const;

    /** 该文档出现过的分支名（最新版本的分支在前）。 */
    QStringList branches(const QString& filePath) const;

    /** 每个分支的最新一条版本。 */
    QVector<VersionRecord> heads(const QString& filePath) const;

    /** 以 parentId 为父的版本（含合并提交）。 */
    QVector<VersionRecord> children(const QString& filePath, const QString& parentId) const;

    /** 创建合并提交：branch 取 local 的分支，parents = {localId, remoteId}。 */
    VersionRecord createMerge(const QString& filePath, const QString& mergedSource,
                              const QString& label, const QString& localId,
                              const QString& remoteId, int maxKeep = 50);

    QString baseDir() const { return m_baseDir; }
    static QString defaultBaseDir();

private:
    QString docDir(const QString& filePath) const;
    QString indexPath(const QString& filePath) const;
    QVector<VersionRecord> readIndex(const QString& filePath) const;
    bool writeIndex(const QString& filePath, const QVector<VersionRecord>& versions) const;

    /** create / createMerge 共用的实现。 */
    VersionRecord createImpl(const QString& filePath, const QString& source,
                             const QString& label, int maxKeep,
                             const QStringList& parentIds, const QString& branch,
                             bool isMerge);

    /** 裁剪旧版本，并保留仍被引用的父版本作为锚点。 */
    void prune(const QString& filePath, QVector<VersionRecord>& versions, int maxKeep) const;

    QString m_baseDir;
};

} // namespace paper
