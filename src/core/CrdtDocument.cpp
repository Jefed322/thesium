#include "CrdtDocument.h"

#include <QJsonValue>

#include <utility>

namespace paper {

namespace {

/** 保留的初始化站点，避免与真实协作者 site 冲突。 */
constexpr char kSeedSite[] = "seed";

/** 正值表示 a 的兄弟优先级高于 b（应排在 b 前面）。 */
int idPriority(const CrdtId& a, const CrdtId& b) {
    if (a.counter != b.counter) return a.counter > b.counter ? 1 : -1;
    if (a.site != b.site) return a.site > b.site ? 1 : -1;
    return 0;
}

qint64 jsonCounter(const QJsonObject& obj, const QString& key) {
    const QJsonValue value = obj.value(key);
    if (value.isString()) {
        bool ok = false;
        const qint64 number = value.toString().trimmed().toLongLong(&ok);
        return ok ? number : 0;
    }
    if (value.isDouble()) return static_cast<qint64>(value.toDouble());
    if (value.isBool()) return value.toBool() ? 1 : 0;
    return 0;
}

CrdtId parseIdString(const QString& text) {
    CrdtId id;
    const int colon = text.lastIndexOf(QLatin1Char(':'));
    if (colon > 0) {
        id.site = text.left(colon);
        id.counter = text.mid(colon + 1).trimmed().toLongLong();
    } else {
        id.site = text;
    }
    return id;
}

}  // namespace

QString CrdtId::toString() const {
    return site + QLatin1Char(':') + QString::number(counter);
}

// ---------------------------------------------------------------- CrdtOperation

QJsonObject CrdtOperation::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("kind"),
               kind == Kind::Insert ? QStringLiteral("insert") : QStringLiteral("delete"));
    obj.insert(QStringLiteral("id"), id.toString());
    obj.insert(QStringLiteral("site"), id.site);
    obj.insert(QStringLiteral("counter"), QJsonValue(static_cast<double>(id.counter)));
    obj.insert(QStringLiteral("parent"), parent.toString());
    obj.insert(QStringLiteral("parentSite"), parent.site);
    obj.insert(QStringLiteral("parentCounter"),
               QJsonValue(static_cast<double>(parent.counter)));
    obj.insert(QStringLiteral("text"), text);
    obj.insert(QStringLiteral("siteCounter"),
               QJsonValue(static_cast<double>(siteCounter)));
    return obj;
}

CrdtOperation CrdtOperation::fromJson(const QJsonObject& obj) {
    CrdtOperation op;
    const QString kind = obj.value(QStringLiteral("kind")).toString().trimmed().toLower();
    op.kind = (kind == QStringLiteral("delete") || kind == QStringLiteral("remove") ||
               kind == QStringLiteral("del") || kind == QStringLiteral("1"))
                  ? Kind::Delete
                  : Kind::Insert;

    QString site = obj.value(QStringLiteral("site")).toString();
    qint64 counter = jsonCounter(obj, QStringLiteral("counter"));
    if (site.isEmpty()) {
        const CrdtId parsed = parseIdString(obj.value(QStringLiteral("id")).toString());
        site = parsed.site;
        counter = parsed.counter;
    }
    op.id.site = site;
    op.id.counter = counter;

    QString parentSite = obj.value(QStringLiteral("parentSite")).toString();
    qint64 parentCounter = jsonCounter(obj, QStringLiteral("parentCounter"));
    if (parentSite.isEmpty()) {
        const CrdtId parsed = parseIdString(obj.value(QStringLiteral("parent")).toString());
        parentSite = parsed.site;
        parentCounter = parsed.counter;
    }
    op.parent.site = parentSite;
    op.parent.counter = parentCounter;

    op.text = obj.value(QStringLiteral("text")).toString();
    if (obj.contains(QStringLiteral("siteCounter"))) {
        op.siteCounter = jsonCounter(obj, QStringLiteral("siteCounter"));
    } else {
        op.siteCounter = counter;
    }
    return op;
}

// ---------------------------------------------------------------- CrdtDocument

CrdtDocument::CrdtDocument(QString siteId) : siteId_(std::move(siteId)) {}

void CrdtDocument::setSiteId(const QString& siteId) { siteId_ = siteId; }

QString CrdtDocument::siteId() const { return siteId_; }

void CrdtDocument::initialize(const QString& text) {
    nodes_.clear();
    appliedIds_.clear();
    pendingInserts_.clear();
    pendingDeletes_.clear();
    localCounter_ = 0;

    CrdtId anchor;  // 空 id 代表虚拟 head
    for (int i = 0; i < text.size(); ++i) {
        CrdtId id;
        id.site = QString::fromLatin1(kSeedSite);
        id.counter = i;
        CrdtOperation op;
        op.kind = CrdtOperation::Kind::Insert;
        op.id = id;
        op.parent = anchor;
        op.text = QString(text.at(i));
        op.siteCounter = i;
        integrate(op);
        appliedIds_.insert(id.toString());
        anchor = id;
    }
    // 本地 counter 从种子长度之后开始，保证本地节点优先级高于种子链。
    localCounter_ = text.size();
}

QString CrdtDocument::text() const {
    QString result;
    int total = 0;
    for (const Node& node : nodes_) {
        if (!node.deleted) total += node.text.size();
    }
    result.reserve(total);
    for (const Node& node : nodes_) {
        if (!node.deleted) result += node.text;
    }
    return result;
}

int CrdtDocument::indexOf(const CrdtId& id) const {
    for (int i = 0; i < nodes_.size(); ++i) {
        if (nodes_.at(i).id == id) return i;
    }
    return -1;
}

bool CrdtDocument::parentAvailable(const CrdtId& parent) const {
    return parent.site.isEmpty() || indexOf(parent) >= 0;
}

void CrdtDocument::integrate(const CrdtOperation& op) {
    Node node;
    node.id = op.id;
    node.parent = op.parent;
    node.text = op.text;
    node.deleted = false;

    int parentIndex = -1;
    int parentDepth = 0;
    if (!op.parent.site.isEmpty()) {
        parentIndex = indexOf(op.parent);
        if (parentIndex >= 0) parentDepth = nodes_.at(parentIndex).depth;
    }
    const int siblingDepth = parentDepth + 1;
    node.depth = siblingDepth;

    // RGA：从 parent 之后开始，跳过所有优先级更高的兄弟及其整棵子树，
    // 在第一个优先级更低的兄弟之前插入。线性序是前序遍历，depth 可界定子树。
    int i = parentIndex + 1;
    while (i < nodes_.size() && nodes_.at(i).depth > parentDepth) {
        if (nodes_.at(i).depth == siblingDepth &&
            idPriority(nodes_.at(i).id, node.id) > 0) {
            const int depth = nodes_.at(i).depth;
            ++i;
            while (i < nodes_.size() && nodes_.at(i).depth > depth) ++i;
        } else if (nodes_.at(i).depth == siblingDepth) {
            break;
        } else {
            ++i;  // 更高深度的后代节点，不能单独作为兄弟比较
        }
    }
    nodes_.insert(i, node);
}

void CrdtDocument::applyDeletesFor(const CrdtId& id) {
    for (int i = 0; i < pendingDeletes_.size();) {
        if (pendingDeletes_.at(i).parent == id) {
            const int index = indexOf(id);
            if (index >= 0) nodes_[index].deleted = true;
            pendingDeletes_.removeAt(i);
        } else {
            ++i;
        }
    }
}

void CrdtDocument::drainPending() {
    bool progress = true;
    while (progress) {
        progress = false;

        for (int i = 0; i < pendingInserts_.size();) {
            const CrdtOperation op = pendingInserts_.at(i);
            if (appliedIds_.contains(op.id.toString()) || indexOf(op.id) >= 0) {
                pendingInserts_.removeAt(i);
                progress = true;
                continue;
            }
            if (parentAvailable(op.parent)) {
                integrate(op);
                appliedIds_.insert(op.id.toString());
                applyDeletesFor(op.id);
                pendingInserts_.removeAt(i);
                progress = true;
            } else {
                ++i;
            }
        }

        for (int i = 0; i < pendingDeletes_.size();) {
            const int index = indexOf(pendingDeletes_.at(i).parent);
            if (index >= 0) {
                nodes_[index].deleted = true;
                pendingDeletes_.removeAt(i);
                progress = true;
            } else {
                ++i;
            }
        }
    }
}

qint64 CrdtDocument::nextCounter() { return localCounter_++; }

CrdtOperation CrdtDocument::makeOperation(CrdtOperation::Kind kind, const CrdtId& id,
                                           const CrdtId& parent, const QString& text) const {
    CrdtOperation op;
    op.kind = kind;
    op.id = id;
    op.parent = parent;
    op.text = text;
    op.siteCounter = id.counter;
    return op;
}

QVector<CrdtOperation> CrdtDocument::localReplace(int position, int removeLength,
                                                   const QString& insertText) {
    QVector<int> visible;
    visible.reserve(nodes_.size());
    for (int i = 0; i < nodes_.size(); ++i) {
        if (!nodes_.at(i).deleted) visible.append(i);
    }

    const int count = visible.size();
    const int pos = qBound(0, position, count);
    const int length = qBound(0, removeLength, count - pos);
    if (length == 0 && insertText.isEmpty()) return {};

    QVector<CrdtOperation> ops;

    // 1) 删除区间内所有可见节点（tombstone）。
    for (int k = 0; k < length; ++k) {
        CrdtId opId;
        opId.site = siteId_;
        opId.counter = nextCounter();
        ops.append(makeOperation(CrdtOperation::Kind::Delete, opId,
                                 nodes_.at(visible.at(pos + k)).id, QString()));
    }

    // 2) 插入链：锚点为被删区间最后一个节点；无删除时取 position 前一个可见节点。
    CrdtId anchor;
    if (length > 0) {
        anchor = nodes_.at(visible.at(pos + length - 1)).id;
    } else if (pos > 0) {
        anchor = nodes_.at(visible.at(pos - 1)).id;
    }
    for (int i = 0; i < insertText.size(); ++i) {
        CrdtId id;
        id.site = siteId_;
        id.counter = nextCounter();
        ops.append(makeOperation(CrdtOperation::Kind::Insert, id, anchor,
                                 QString(insertText.at(i))));
        anchor = id;
    }

    // 本地也要经过统一的 apply 路径，保证本地状态与远端一致。
    for (const CrdtOperation& op : ops) applyRemote(op);
    return ops;
}

QVector<CrdtOperation> CrdtDocument::diffToOperations(const QString& newText) {
    const QString current = text();
    if (current == newText) return {};

    const int oldSize = current.size();
    const int newSize = newText.size();
    int prefix = 0;
    while (prefix < oldSize && prefix < newSize &&
           current.at(prefix) == newText.at(prefix)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < oldSize - prefix && suffix < newSize - prefix &&
           current.at(oldSize - 1 - suffix) == newText.at(newSize - 1 - suffix)) {
        ++suffix;
    }

    const int removeLength = oldSize - prefix - suffix;
    const QString insertText = newText.mid(prefix, newSize - prefix - suffix);
    return localReplace(prefix, removeLength, insertText);
}

bool CrdtDocument::applyRemote(const CrdtOperation& op) {
    if (op.id.site.isEmpty()) return false;
    const QString key = op.id.toString();
    if (appliedIds_.contains(key)) return false;

    if (op.kind == CrdtOperation::Kind::Insert) {
        // 自引用或重复节点：记录 id 后丢弃，避免死循环 / 重复节点。
        if (op.id == op.parent || indexOf(op.id) >= 0) {
            appliedIds_.insert(key);
            return false;
        }
        if (!parentAvailable(op.parent)) {
            pendingInserts_.append(op);
            return false;
        }
        integrate(op);
        appliedIds_.insert(key);
        applyDeletesFor(op.id);
        drainPending();
        return true;
    }

    // Delete：目标不存在时缓存，待 Insert 到达后补删。
    appliedIds_.insert(key);
    if (op.parent.site.isEmpty()) return false;
    const int index = indexOf(op.parent);
    if (index < 0) {
        pendingDeletes_.append(op);
        return false;
    }
    if (nodes_.at(index).deleted) return false;
    nodes_[index].deleted = true;
    drainPending();
    return true;
}

bool CrdtDocument::applyRemote(const QVector<CrdtOperation>& ops) {
    bool changed = false;
    for (const CrdtOperation& op : ops) {
        if (applyRemote(op)) changed = true;
    }
    return changed;
}

QJsonArray CrdtDocument::toJsonArray(const QVector<CrdtOperation>& ops) {
    QJsonArray array;
    for (const CrdtOperation& op : ops) array.append(op.toJson());
    return array;
}

QVector<CrdtOperation> CrdtDocument::fromJsonArray(const QJsonArray& arr) {
    QVector<CrdtOperation> ops;
    ops.reserve(arr.size());
    for (const QJsonValue& value : arr) {
        if (value.isObject()) ops.append(CrdtOperation::fromJson(value.toObject()));
    }
    return ops;
}

}  // namespace paper
