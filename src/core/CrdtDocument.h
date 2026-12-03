#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QVector>

namespace paper {

/** 节点 / 操作的唯一标识：站点 + 站点内单调递增计数。 */
struct CrdtId {
    QString site;
    qint64 counter = 0;

    QString toString() const;  // "site:counter"
    bool operator==(const CrdtId& other) const {
        return site == other.site && counter == other.counter;
    }
    bool operator!=(const CrdtId& other) const { return !(*this == other); }
};

/**
 * 序列 CRDT 操作。
 * Insert：id 为新节点标识，parent 为插入锚点，text 为若干 UTF-16 单元。
 * Delete：id 为操作自身标识，parent 为被删除（置 tombstone）的节点标识。
 */
struct CrdtOperation {
    enum class Kind { Insert, Delete };

    Kind kind = Kind::Insert;
    CrdtId id;
    CrdtId parent;
    QString text;
    qint64 siteCounter = 0;

    QJsonObject toJson() const;
    static CrdtOperation fromJson(const QJsonObject& obj);
};

/**
 * 基于 RGA（Replicated Growable Array）的字符级序列 CRDT。
 *
 * 收敛策略：
 *  - 每个字符一个节点，带唯一 (site,counter) 与 parent；同 parent 的兄弟按
 *    counter 降序、site 字典序降序排列，确定性且与应用顺序无关。
 *  - 删除为 tombstone，不物理移除节点，因此不会破坏子树结构。
 *  - 乱序到达时：父节点缺失的 Insert 进入 pendingInserts_，目标缺失的
 *    Delete 进入 pendingDeletes_，每次 applyRemote 后重试至无进展。
 */
class CrdtDocument {
public:
    explicit CrdtDocument(QString siteId);

    void setSiteId(const QString& siteId);
    void initialize(const QString& text);  // 用保留站点 "seed" 重置整段文本
    QString text() const;                  // 可见文本（排除 tombstone）
    QString siteId() const;

    // 本地替换：删除 position 起 removeLength 个可见字符，再插入 insertText。
    // 返回应广播的操作（delete ops 在前，insert ops 在后），且已应用到本地状态。
    QVector<CrdtOperation> localReplace(int position, int removeLength,
                                         const QString& insertText);

    // 将编辑器新文本与当前 CRDT 文本做前后公共前缀/后缀压缩后调用 localReplace。
    QVector<CrdtOperation> diffToOperations(const QString& newText);

    bool applyRemote(const CrdtOperation& op);
    bool applyRemote(const QVector<CrdtOperation>& ops);

    static QJsonArray toJsonArray(const QVector<CrdtOperation>& ops);
    static QVector<CrdtOperation> fromJsonArray(const QJsonArray& arr);

private:
    struct Node {
        CrdtId id;
        CrdtId parent;
        QString text;
        bool deleted = false;
        int depth = 0;  // 树深度，用于 O(1) 判定子树边界（线性序为前序遍历）
    };

    QString siteId_;
    qint64 localCounter_ = 0;
    QVector<Node> nodes_;                 // 线性序（含 tombstone）
    QSet<QString> appliedIds_;            // 已处理操作 id，保证幂等
    QVector<CrdtOperation> pendingInserts_;
    QVector<CrdtOperation> pendingDeletes_;

    int indexOf(const CrdtId& id) const;
    bool parentAvailable(const CrdtId& parent) const;
    void integrate(const CrdtOperation& op);
    void applyDeletesFor(const CrdtId& id);
    void drainPending();
    qint64 nextCounter();
    CrdtOperation makeOperation(CrdtOperation::Kind kind, const CrdtId& id,
                               const CrdtId& parent, const QString& text) const;
};

}  // namespace paper
