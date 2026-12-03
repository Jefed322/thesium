#pragma once

#include <QColor>
#include <QString>
#include <QVector>

namespace paper::sync {

/** 在线协作者状态（远端光标/选区，为未来协同编辑预留）。 */
struct Presence {
    QString userId;
    QString displayName;
    QColor color;
    QString filePath;
    int cursorPos = 0;
    int anchorPos = 0;
    qint64 lastSeenMs = 0;
};

/** 远端操作意图（预留给 OT/CRDT 层，当前只定义数据结构）。 */
struct RemoteEdit {
    enum class Kind { Insert, Remove, Replace };
    Kind kind = Kind::Insert;
    QString filePath;
    int position = 0;
    QString text;
    QString userId;
    qint64 timestampMs = 0;
};

/**
 * 协作接口：发布本地 presence、拉取在线成员、提交/拉取远端编辑。
 * 单机版本提供空实现；真实协作服务实现此接口即可接入。
 */
class CollaborationProvider {
public:
    virtual ~CollaborationProvider() = default;
    virtual QString name() const = 0;
    virtual void publishPresence(const Presence& presence) = 0;
    virtual QVector<Presence> listPresence() = 0;
    virtual void submitEdit(const RemoteEdit& edit) = 0;
    virtual QVector<RemoteEdit> fetchEdits(qint64 sinceMs) = 0;
};

/** 单机空实现：不产生任何远端状态。 */
class NullCollaborationProvider : public CollaborationProvider {
public:
    QString name() const override { return QStringLiteral("单机（未启用协作）"); }
    void publishPresence(const Presence&) override {}
    QVector<Presence> listPresence() override { return {}; }
    void submitEdit(const RemoteEdit&) override {}
    QVector<RemoteEdit> fetchEdits(qint64) override { return {}; }
};

} // namespace paper::sync
