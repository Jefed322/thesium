#pragma once

#include <QString>
#include <QStringList>

namespace paper {

/** 文档快照：用于崩溃恢复，源码仍是唯一真相，快照只是未落盘内容的副本。 */
struct DocumentSnapshot {
    QString filePath;          // 空表示未命名文档
    QString source;
    qint64 timestampMs = 0;
    int cursorPos = 0;
    QString mode;              // source / visual
    bool dirty = false;
};

/** 会话状态：最后打开的文件、光标、模式与最近文件列表。 */
struct SessionState {
    QString lastFile;
    int cursorPos = 0;
    QString mode;
    QStringList recents;
};

/**
 * 会话持久化：JSON 文件 + QSaveFile 原子写入。
 * 每个文档按规范化路径的哈希单独存快照；会话状态与最近文件单独存一份。
 */
class SessionStore {
public:
    explicit SessionStore(QString baseDir = {});

    bool saveSnapshot(const DocumentSnapshot& snapshot) const;
    DocumentSnapshot loadSnapshot(const QString& filePath) const;
    bool hasSnapshot(const QString& filePath) const;
    bool clearSnapshot(const QString& filePath) const;

    /** 快照是否比磁盘文件更新（磁盘文件不存在时视为需要恢复）。 */
    bool snapshotIsNewerThanFile(const DocumentSnapshot& snapshot) const;

    bool saveState(const SessionState& state) const;
    SessionState loadState() const;
    void addRecent(const QString& filePath, int max = 10);

    QString baseDir() const { return m_baseDir; }
    static QString defaultBaseDir();

private:
    QString snapshotPath(const QString& filePath) const;
    QString statePath() const;

    QString m_baseDir;
};

} // namespace paper
