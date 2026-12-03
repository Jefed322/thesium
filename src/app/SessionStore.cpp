#include "SessionStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace paper {

namespace {

QString keyFor(const QString& filePath) {
    if (filePath.isEmpty()) return QStringLiteral("untitled");
    const QString canonical = QFileInfo(filePath).canonicalFilePath();
    const QString input = canonical.isEmpty() ? filePath : canonical;
    return QString::fromLatin1(QCryptographicHash::hash(input.toUtf8(),
                                                        QCryptographicHash::Md5).toHex());
}

bool writeJson(const QString& path, const QJsonObject& root) {
    QFileInfo fi(path);
    if (!fi.absoluteDir().mkpath(QStringLiteral("."))) return false;
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return false;
    out.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return out.commit();
}

QJsonObject readJson(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    return doc.isObject() ? doc.object() : QJsonObject{};
}

} // namespace

SessionStore::SessionStore(QString baseDir)
    : m_baseDir(baseDir.isEmpty() ? defaultBaseDir() : std::move(baseDir)) {
    QDir().mkpath(m_baseDir);
}

QString SessionStore::defaultBaseDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::currentPath();
    return QDir(dir).absoluteFilePath(QStringLiteral("sessions"));
}

QString SessionStore::snapshotPath(const QString& filePath) const {
    return QDir(m_baseDir).absoluteFilePath(keyFor(filePath) + QStringLiteral(".snapshot.json"));
}

QString SessionStore::statePath() const {
    return QDir(m_baseDir).absoluteFilePath(QStringLiteral("session.json"));
}

bool SessionStore::saveSnapshot(const DocumentSnapshot& snapshot) const {
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("filePath"), snapshot.filePath);
    root.insert(QStringLiteral("source"), snapshot.source);
    root.insert(QStringLiteral("timestampMs"), snapshot.timestampMs);
    root.insert(QStringLiteral("cursorPos"), snapshot.cursorPos);
    root.insert(QStringLiteral("mode"), snapshot.mode);
    root.insert(QStringLiteral("dirty"), snapshot.dirty);
    return writeJson(snapshotPath(snapshot.filePath), root);
}

DocumentSnapshot SessionStore::loadSnapshot(const QString& filePath) const {
    const QJsonObject root = readJson(snapshotPath(filePath));
    if (root.isEmpty() || root.value(QStringLiteral("version")).toInt() != 1) return {};
    DocumentSnapshot s;
    s.filePath = root.value(QStringLiteral("filePath")).toString();
    s.source = root.value(QStringLiteral("source")).toString();
    s.timestampMs = static_cast<qint64>(
        root.value(QStringLiteral("timestampMs")).toDouble());
    s.cursorPos = root.value(QStringLiteral("cursorPos")).toInt();
    s.mode = root.value(QStringLiteral("mode")).toString();
    s.dirty = root.value(QStringLiteral("dirty")).toBool();
    return s;
}

bool SessionStore::hasSnapshot(const QString& filePath) const {
    return QFileInfo::exists(snapshotPath(filePath));
}

bool SessionStore::clearSnapshot(const QString& filePath) const {
    return !QFileInfo::exists(snapshotPath(filePath)) || QFile::remove(snapshotPath(filePath));
}

bool SessionStore::snapshotIsNewerThanFile(const DocumentSnapshot& snapshot) const {
    if (!snapshot.dirty) return false;
    if (snapshot.filePath.isEmpty()) return true;
    const QFileInfo fi(snapshot.filePath);
    if (!fi.exists()) return true;
    return snapshot.timestampMs > fi.lastModified().toMSecsSinceEpoch();
}

bool SessionStore::saveState(const SessionState& state) const {
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("lastFile"), state.lastFile);
    root.insert(QStringLiteral("cursorPos"), state.cursorPos);
    root.insert(QStringLiteral("mode"), state.mode);
    QJsonArray recents;
    for (const QString& path : state.recents) recents.append(path);
    root.insert(QStringLiteral("recents"), recents);
    return writeJson(statePath(), root);
}

SessionState SessionStore::loadState() const {
    const QJsonObject root = readJson(statePath());
    SessionState state;
    if (root.isEmpty() || root.value(QStringLiteral("version")).toInt() != 1) return state;
    state.lastFile = root.value(QStringLiteral("lastFile")).toString();
    state.cursorPos = root.value(QStringLiteral("cursorPos")).toInt();
    state.mode = root.value(QStringLiteral("mode")).toString();
    const QJsonArray recents = root.value(QStringLiteral("recents")).toArray();
    for (const QJsonValue& v : recents) {
        const QString path = v.toString();
        if (!path.isEmpty() && QFileInfo::exists(path) && !state.recents.contains(path)) {
            state.recents << path;
        }
    }
    return state;
}

void SessionStore::addRecent(const QString& filePath, int max) {
    if (filePath.isEmpty()) return;
    SessionState state = loadState();
    state.recents.removeAll(filePath);
    state.recents.prepend(filePath);
    if (max > 0 && state.recents.size() > max) state.recents = state.recents.mid(0, max);
    saveState(state);
}

} // namespace paper
