#pragma once

#include <QString>
#include <QVector>

namespace paper {

enum class RevisionState { Open, Accepted, Rejected };

/** 源码中的右开区间 [start, end)，单位是源码字符偏移。 */
struct SourceRange {
    int start = 0;
    int end = 0;
};

/**
 * 一个修订记录。oldRange 指向 canonical 源码中的原文位置；
 * inserted / deleted 是待应用的文本，绝不写回源码里的修订宏。
 */
struct Revision {
    QString id;
    QString author;
    QString anchorId;
    QString contextHash;
    SourceRange oldRange;
    QString inserted;
    QString deleted;
    RevisionState state = RevisionState::Open;
    qint64 timestamp = 0;
};

/** 批注同样只存在于旁车文件，quote 是被批注的文本快照。 */
struct Comment {
    QString id;
    QString anchorId;
    QString quote;
    QString author;
    QString text;
    bool resolved = false;
};

/**
 * 接受/拒绝的产物：交给调用方去执行源码编辑，本层不持有 DocumentModel。
 * valid=false 表示状态已变但源码无需改动（例如拒绝一个仍未应用的修订）。
 */
struct SourceChange {
    bool valid = false;
    int pos = 0;
    int removed = 0;
    QString inserted;
    QString label;
};

/**
 * 修订/批注旁车层：JSON 文件位于 <baseDir>/.paperstudio/ 下，
 * 用 QSaveFile 原子写入。源码文件从不包含任何修订标记。
 */
class RevisionLayer {
public:
    explicit RevisionLayer(QString baseDir = QString());

    QString baseDir() const { return m_baseDir; }
    QString sidecarDir() const;
    QString revisionsPath() const;
    QString commentsPath() const;

    bool load();
    bool save() const;

    Revision addRevision(const QString& anchorId, const QString& author,
                         const SourceRange& oldRange, const QString& inserted,
                         const QString& deleted,
                         const QString& contextHash = QString());
    Comment addComment(const QString& anchorId, const QString& quote,
                       const QString& author, const QString& text);

    /** 状态置为 Accepted，并返回"用 inserted 替换 oldRange"的源码变更。 */
    bool accept(const QString& id, SourceChange* out = nullptr);
    /**
     * 状态置为 Rejected。若此前已被接受，返回"用 deleted 还原插入片段"的反向变更；
     * 若仍是 Open，源码未受影响，out->valid=false。
     */
    bool reject(const QString& id, SourceChange* out = nullptr);
    /** 拒绝全部尚未拒绝的修订；返回处理的条数。 */
    int rejectAll(QVector<SourceChange>* out = nullptr);

    QVector<Revision> byAnchor(const QString& anchorId) const;
    QVector<Comment> commentsByAnchor(const QString& anchorId) const;
    const QVector<Revision>& revisions() const { return m_revisions; }
    const QVector<Comment>& comments() const { return m_comments; }

    bool resolveComment(const QString& id, bool resolved = true);
    void clear();

    static QString stateName(RevisionState state);
    static RevisionState stateFromName(const QString& name);

private:
    int revisionIndex(const QString& id) const;
    bool changeState(const QString& id, RevisionState target, SourceChange* out);

    QString m_baseDir;
    QVector<Revision> m_revisions;
    QVector<Comment> m_comments;
};

} // namespace paper
