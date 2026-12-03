#include "LocalSyncProvider.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QDateTime>

namespace paper::sync {

namespace {

bool writeJson(const QString& path, const QJsonObject& root) {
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

LocalSyncProvider::LocalSyncProvider(QString rootDir)
    : m_rootDir(std::move(rootDir)) {
    QDir().mkpath(m_rootDir);
    if (!QFileInfo::exists(statePath())) {
        writeState({});
    }
}

QString LocalSyncProvider::normalize(const QString& path) {
    QString p = path.trimmed();
    while (p.startsWith(QLatin1Char('/'))) p.remove(0, 1);
    // 拒绝越界路径（不允许 ..）
    const QStringList parts = p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList safe;
    for (const QString& part : parts) {
        if (part == QStringLiteral("..")) continue;
        if (part == QStringLiteral(".")) continue;
        safe << part;
    }
    return safe.join(QLatin1Char('/'));
}

QString LocalSyncProvider::statePath() const {
    return QDir(m_rootDir).absoluteFilePath(QStringLiteral(".paper-sync-state.json"));
}

QVector<RemoteFile> LocalSyncProvider::readState() const {
    const QJsonObject root = readJson(statePath());
    QVector<RemoteFile> result;
    const QJsonArray arr = root.value(QStringLiteral("files")).toArray();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        RemoteFile f;
        f.path = o.value(QStringLiteral("path")).toString();
        f.revision = static_cast<qint64>(o.value(QStringLiteral("revision")).toDouble());
        f.modifiedMs = static_cast<qint64>(o.value(QStringLiteral("modifiedMs")).toDouble());
        f.etag = o.value(QStringLiteral("etag")).toString();
        result.append(f);
    }
    return result;
}

bool LocalSyncProvider::writeState(const QVector<RemoteFile>& files) const {
    QJsonArray arr;
    for (const RemoteFile& f : files) {
        QJsonObject o;
        o.insert(QStringLiteral("path"), f.path);
        o.insert(QStringLiteral("revision"), f.revision);
        o.insert(QStringLiteral("modifiedMs"), f.modifiedMs);
        o.insert(QStringLiteral("etag"), f.etag);
        arr.append(o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("files"), arr);
    return writeJson(statePath(), root);
}

QString LocalSyncProvider::name() const {
    return QStringLiteral("本地目录（同步测试后端）");
}

bool LocalSyncProvider::ping() {
    return QFileInfo::exists(m_rootDir) && QFileInfo(m_rootDir).isDir();
}

QVector<RemoteFile> LocalSyncProvider::list() {
    QVector<RemoteFile> files = readState();
    for (RemoteFile& f : files) {
        QFile file(QDir(m_rootDir).absoluteFilePath(f.path));
        if (file.open(QIODevice::ReadOnly)) {
            f.content = file.readAll();
            file.close();
        }
    }
    return files;
}

RemoteFile LocalSyncProvider::fetch(const QString& path) {
    const QString key = normalize(path);
    for (const RemoteFile& f : readState()) {
        if (f.path != key) continue;
        RemoteFile result = f;
        QFile file(QDir(m_rootDir).absoluteFilePath(key));
        if (file.open(QIODevice::ReadOnly)) {
            result.content = file.readAll();
            file.close();
        }
        return result;
    }
    return {};
}

bool LocalSyncProvider::has(const QString& path) {
    const QString key = normalize(path);
    for (const RemoteFile& f : readState()) {
        if (f.path == key) return true;
    }
    return false;
}

SyncResult LocalSyncProvider::put(const QString& path, const QByteArray& content,
                                  qint64 expectedRevision) {
    const QString key = normalize(path);
    if (key.isEmpty()) return {false, QStringLiteral("路径为空"), {}};

    QVector<RemoteFile> files = readState();
    int index = -1;
    for (int i = 0; i < files.size(); ++i) {
        if (files.at(i).path == key) { index = i; break; }
    }

    if (expectedRevision >= 0) {
        if (index < 0 || files.at(index).revision != expectedRevision) {
            return {false, QStringLiteral("conflict: 远端修订号已变化"), {}};
        }
    }

    const QString target = QDir(m_rootDir).absoluteFilePath(key);
    QDir().mkpath(QFileInfo(target).absolutePath());
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly)) {
        return {false, out.errorString(), {}};
    }
    out.write(content);
    if (!out.commit()) {
        return {false, out.errorString(), {}};
    }

    RemoteFile updated;
    updated.path = key;
    updated.content = content;
    updated.modifiedMs = QDateTime::currentMSecsSinceEpoch();
    updated.revision = index >= 0 ? files.at(index).revision + 1 : 1;
    updated.etag = QString::fromLatin1(
        QCryptographicHash::hash(content, QCryptographicHash::Md5).toHex());

    if (index >= 0) files[index] = updated;
    else files.append(updated);

    if (!writeState(files)) {
        return {false, QStringLiteral("状态写入失败"), {}};
    }
    return {true, QStringLiteral("已推送"), {key}};
}

bool LocalSyncProvider::remove(const QString& path) {
    const QString key = normalize(path);
    QVector<RemoteFile> files = readState();
    for (int i = 0; i < files.size(); ++i) {
        if (files.at(i).path == key) {
            files.removeAt(i);
            QFile::remove(QDir(m_rootDir).absoluteFilePath(key));
            return writeState(files);
        }
    }
    return false;
}

} // namespace paper::sync
