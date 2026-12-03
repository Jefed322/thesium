#include "RevisionLayer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>
#include <QUuid>

namespace paper {

namespace {

const char* const kSidecarDir = ".paperstudio";
const char* const kRevisionsFile = "revisions.json";
const char* const kCommentsFile = "comments.json";

QJsonObject rangeToJson(const SourceRange& range) {
    QJsonObject o;
    o.insert(QStringLiteral("start"), range.start);
    o.insert(QStringLiteral("end"), range.end);
    return o;
}

SourceRange rangeFromJson(const QJsonObject& o) {
    SourceRange range;
    range.start = o.value(QStringLiteral("start")).toInt();
    range.end = o.value(QStringLiteral("end")).toInt();
    if (range.end < range.start) range.end = range.start;
    return range;
}

QJsonObject revisionToJson(const Revision& r) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), r.id);
    o.insert(QStringLiteral("author"), r.author);
    o.insert(QStringLiteral("anchorId"), r.anchorId);
    o.insert(QStringLiteral("contextHash"), r.contextHash);
    o.insert(QStringLiteral("oldRange"), rangeToJson(r.oldRange));
    o.insert(QStringLiteral("inserted"), r.inserted);
    o.insert(QStringLiteral("deleted"), r.deleted);
    o.insert(QStringLiteral("state"), RevisionLayer::stateName(r.state));
    o.insert(QStringLiteral("timestamp"),
             QJsonValue(static_cast<double>(r.timestamp)));
    return o;
}

Revision revisionFromJson(const QJsonObject& o) {
    Revision r;
    r.id = o.value(QStringLiteral("id")).toString();
    r.author = o.value(QStringLiteral("author")).toString();
    r.anchorId = o.value(QStringLiteral("anchorId")).toString();
    r.contextHash = o.value(QStringLiteral("contextHash")).toString();
    r.oldRange = rangeFromJson(o.value(QStringLiteral("oldRange")).toObject());
    r.inserted = o.value(QStringLiteral("inserted")).toString();
    r.deleted = o.value(QStringLiteral("deleted")).toString();
    r.state = RevisionLayer::stateFromName(
        o.value(QStringLiteral("state")).toString());
    r.timestamp = static_cast<qint64>(
        o.value(QStringLiteral("timestamp")).toDouble());
    return r;
}

QJsonObject commentToJson(const Comment& c) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), c.id);
    o.insert(QStringLiteral("anchorId"), c.anchorId);
    o.insert(QStringLiteral("quote"), c.quote);
    o.insert(QStringLiteral("author"), c.author);
    o.insert(QStringLiteral("text"), c.text);
    o.insert(QStringLiteral("resolved"), c.resolved);
    return o;
}

Comment commentFromJson(const QJsonObject& o) {
    Comment c;
    c.id = o.value(QStringLiteral("id")).toString();
    c.anchorId = o.value(QStringLiteral("anchorId")).toString();
    c.quote = o.value(QStringLiteral("quote")).toString();
    c.author = o.value(QStringLiteral("author")).toString();
    c.text = o.value(QStringLiteral("text")).toString();
    c.resolved = o.value(QStringLiteral("resolved")).toBool();
    return c;
}

QJsonArray readArray(const QString& path, bool* ok) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        // 旁车文件尚不存在不是错误，视为空集合。
        if (ok) *ok = true;
        return QJsonArray();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (ok) *ok = doc.isArray() || doc.isEmpty();
    return doc.isArray() ? doc.array() : QJsonArray();
}

bool writeArray(const QString& path, const QJsonArray& array) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    return file.commit();
}

QString newId(const char* prefix) {
    return QString::fromLatin1(prefix) +
           QUuid::createUuid().toString(QUuid::WithoutBraces);
}

} // namespace

RevisionLayer::RevisionLayer(QString baseDir)
    : m_baseDir(baseDir.isEmpty() ? QDir::currentPath() : baseDir) {}

QString RevisionLayer::sidecarDir() const {
    return QDir(m_baseDir).filePath(QString::fromLatin1(kSidecarDir));
}

QString RevisionLayer::revisionsPath() const {
    return QDir(sidecarDir()).filePath(QString::fromLatin1(kRevisionsFile));
}

QString RevisionLayer::commentsPath() const {
    return QDir(sidecarDir()).filePath(QString::fromLatin1(kCommentsFile));
}

QString RevisionLayer::stateName(RevisionState state) {
    switch (state) {
    case RevisionState::Accepted: return QStringLiteral("accepted");
    case RevisionState::Rejected: return QStringLiteral("rejected");
    case RevisionState::Open:
    default: return QStringLiteral("open");
    }
}

RevisionState RevisionLayer::stateFromName(const QString& name) {
    const QString lower = name.trimmed().toLower();
    if (lower == QStringLiteral("accepted")) return RevisionState::Accepted;
    if (lower == QStringLiteral("rejected")) return RevisionState::Rejected;
    return RevisionState::Open;
}

bool RevisionLayer::load() {
    bool revOk = true;
    const QJsonArray revArray = readArray(revisionsPath(), &revOk);
    m_revisions.clear();
    for (const QJsonValue& v : revArray) {
        const Revision r = revisionFromJson(v.toObject());
        if (!r.id.isEmpty()) m_revisions.append(r);
    }

    bool cmtOk = true;
    const QJsonArray cmtArray = readArray(commentsPath(), &cmtOk);
    m_comments.clear();
    for (const QJsonValue& v : cmtArray) {
        const Comment c = commentFromJson(v.toObject());
        if (!c.id.isEmpty()) m_comments.append(c);
    }
    return revOk && cmtOk;
}

bool RevisionLayer::save() const {
    if (!QDir().mkpath(sidecarDir())) return false;

    QJsonArray revArray;
    for (const Revision& r : m_revisions) revArray.append(revisionToJson(r));
    QJsonArray cmtArray;
    for (const Comment& c : m_comments) cmtArray.append(commentToJson(c));

    return writeArray(revisionsPath(), revArray) &&
           writeArray(commentsPath(), cmtArray);
}

Revision RevisionLayer::addRevision(const QString& anchorId,
                                    const QString& author,
                                    const SourceRange& oldRange,
                                    const QString& inserted,
                                    const QString& deleted,
                                    const QString& contextHash) {
    Revision r;
    r.id = newId("rev-");
    r.author = author;
    r.anchorId = anchorId;
    r.contextHash = contextHash;
    r.oldRange = oldRange;
    r.inserted = inserted;
    r.deleted = deleted;
    r.state = RevisionState::Open;
    r.timestamp = QDateTime::currentMSecsSinceEpoch();
    m_revisions.append(r);
    return r;
}

Comment RevisionLayer::addComment(const QString& anchorId, const QString& quote,
                                  const QString& author, const QString& text) {
    Comment c;
    c.id = newId("cmt-");
    c.anchorId = anchorId;
    c.quote = quote;
    c.author = author;
    c.text = text;
    c.resolved = false;
    m_comments.append(c);
    return c;
}

int RevisionLayer::revisionIndex(const QString& id) const {
    for (int i = 0; i < m_revisions.size(); ++i) {
        if (m_revisions.at(i).id == id) return i;
    }
    return -1;
}

bool RevisionLayer::changeState(const QString& id, RevisionState target,
                                SourceChange* out) {
    SourceChange empty;
    if (out) *out = empty;

    const int index = revisionIndex(id);
    if (index < 0) return false;

    Revision& r = m_revisions[index];
    const RevisionState previous = r.state;
    if (previous == target) return true; // 幂等：不再产生源码变更

    if (target == RevisionState::Accepted) {
        SourceChange change;
        change.valid = true;
        change.pos = r.oldRange.start;
        change.removed = qMax(0, r.oldRange.end - r.oldRange.start);
        change.inserted = r.inserted;
        change.label = QStringLiteral("accept-revision");
        if (out) *out = change;
    } else {
        // 拒绝未应用的修订不改源码；拒绝已接受的修订要反向还原。
        if (previous == RevisionState::Accepted) {
            SourceChange change;
            change.valid = true;
            change.pos = r.oldRange.start;
            change.removed = r.inserted.size();
            change.inserted = r.deleted;
            change.label = QStringLiteral("reject-revision");
            if (out) *out = change;
        }
    }

    r.state = target;
    return true;
}

bool RevisionLayer::accept(const QString& id, SourceChange* out) {
    return changeState(id, RevisionState::Accepted, out);
}

bool RevisionLayer::reject(const QString& id, SourceChange* out) {
    return changeState(id, RevisionState::Rejected, out);
}

int RevisionLayer::rejectAll(QVector<SourceChange>* out) {
    int count = 0;
    for (const Revision& r : m_revisions) {
        if (r.state == RevisionState::Rejected) continue;
        SourceChange change;
        if (reject(r.id, &change)) {
            ++count;
            if (out && change.valid) out->append(change);
        }
    }
    return count;
}

QVector<Revision> RevisionLayer::byAnchor(const QString& anchorId) const {
    QVector<Revision> found;
    for (const Revision& r : m_revisions) {
        if (r.anchorId == anchorId) found.append(r);
    }
    return found;
}

QVector<Comment> RevisionLayer::commentsByAnchor(const QString& anchorId) const {
    QVector<Comment> found;
    for (const Comment& c : m_comments) {
        if (c.anchorId == anchorId) found.append(c);
    }
    return found;
}

bool RevisionLayer::resolveComment(const QString& id, bool resolved) {
    for (Comment& c : m_comments) {
        if (c.id == id) {
            c.resolved = resolved;
            return true;
        }
    }
    return false;
}

void RevisionLayer::clear() {
    m_revisions.clear();
    m_comments.clear();
}

} // namespace paper
