#include "VersionStore.h"

#include <QDateTime>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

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

QJsonObject toJson(const VersionRecord& v) {
    QJsonObject o;
    o.insert(QStringLiteral("id"), v.id);
    o.insert(QStringLiteral("filePath"), v.filePath);
    o.insert(QStringLiteral("label"), v.label);
    o.insert(QStringLiteral("timestampMs"), v.timestampMs);
    o.insert(QStringLiteral("sizeChars"), v.sizeChars);

    QJsonArray parents;
    for (const QString& p : v.parents) parents.append(p);
    o.insert(QStringLiteral("parents"), parents);
    o.insert(QStringLiteral("branch"), v.branch);
    o.insert(QStringLiteral("isMerge"), v.isMerge);
    o.insert(QStringLiteral("anchor"), v.isAnchor);
    return o;
}

VersionRecord fromJson(const QJsonObject& o) {
    VersionRecord v;
    v.id = o.value(QStringLiteral("id")).toString();
    v.filePath = o.value(QStringLiteral("filePath")).toString();
    v.label = o.value(QStringLiteral("label")).toString();
    v.timestampMs = static_cast<qint64>(o.value(QStringLiteral("timestampMs")).toDouble());
    v.sizeChars = o.value(QStringLiteral("sizeChars")).toInt();

    const QJsonArray parents = o.value(QStringLiteral("parents")).toArray();
    for (const QJsonValue& p : parents) v.parents.append(p.toString());
    v.branch = o.value(QStringLiteral("branch")).toString(QStringLiteral("main"));
    v.isMerge = o.value(QStringLiteral("isMerge")).toBool();
    v.isAnchor = o.value(QStringLiteral("anchor")).toBool();
    return v;
}

} // namespace

VersionStore::VersionStore(QString baseDir)
    : m_baseDir(baseDir.isEmpty() ? defaultBaseDir() : std::move(baseDir)) {
    QDir().mkpath(m_baseDir);
}

QString VersionStore::defaultBaseDir() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) dir = QDir::currentPath();
    return QDir(dir).absoluteFilePath(QStringLiteral("versions"));
}

QString VersionStore::docDir(const QString& filePath) const {
    return QDir(m_baseDir).absoluteFilePath(keyFor(filePath));
}

QString VersionStore::indexPath(const QString& filePath) const {
    return QDir(docDir(filePath)).absoluteFilePath(QStringLiteral("index.json"));
}

QVector<VersionRecord> VersionStore::readIndex(const QString& filePath) const {
    const QJsonObject root = readJson(indexPath(filePath));
    QVector<VersionRecord> result;
    const QJsonArray arr = root.value(QStringLiteral("versions")).toArray();
    for (const QJsonValue& v : arr) {
        const VersionRecord rec = fromJson(v.toObject());
        if (!rec.id.isEmpty()) result.append(rec);
    }
    return result;
}

bool VersionStore::writeIndex(const QString& filePath,
                              const QVector<VersionRecord>& versions) const {
    QDir().mkpath(docDir(filePath));
    QJsonArray arr;
    for (const VersionRecord& v : versions) arr.append(toJson(v));
    QJsonObject root;
    root.insert(QStringLiteral("version"), 2);
    root.insert(QStringLiteral("filePath"), filePath);
    root.insert(QStringLiteral("versions"), arr);
    return writeJson(indexPath(filePath), root);
}

VersionRecord VersionStore::create(const QString& filePath, const QString& source,
                                   const QString& label, int maxKeep,
                                   const QStringList& parentIds,
                                   const QString& branch) {
    return createImpl(filePath, source, label, maxKeep, parentIds, branch, false);
}

VersionRecord VersionStore::createImpl(const QString& filePath, const QString& source,
                                       const QString& label, int maxKeep,
                                       const QStringList& parentIds, const QString& branch,
                                       bool isMerge) {
    VersionRecord rec;
    rec.filePath = filePath;
    rec.label = label;
    rec.source = source;
    rec.sizeChars = source.size();
    rec.timestampMs = QDateTime::currentMSecsSinceEpoch();
    rec.branch = branch.isEmpty() ? QStringLiteral("main") : branch;
    rec.isMerge = isMerge;

    QVector<VersionRecord> versions = readIndex(filePath);
    // 同一毫秒内多次创建时保证 id 唯一（保持 v3 的生成规则）。
    int sameMs = 0;
    for (const VersionRecord& v : versions) {
        if (v.timestampMs == rec.timestampMs) ++sameMs;
    }
    rec.id = QStringLiteral("v%1-%2").arg(rec.timestampMs).arg(sameMs);

    if (parentIds.isEmpty()) {
        // 自动父：当前分支的最新版本。index 按创建顺序 prepend，读取结果即最新在前，
        // 避免同一毫秒内时间戳相同时排序不稳定。
        for (const VersionRecord& v : versions) {
            if (v.branch == rec.branch) {
                rec.parents.append(v.id);
                break;
            }
        }
    } else {
        rec.parents = parentIds;
    }

    QDir().mkpath(docDir(filePath));
    const QString contentPath = QDir(docDir(filePath)).absoluteFilePath(rec.id + QStringLiteral(".tex"));
    {
        QSaveFile out(contentPath);
        if (!out.open(QIODevice::WriteOnly)) return {};
        out.write(source.toUtf8());
        if (!out.commit()) return {};
    }

    versions.prepend(rec);
    if (maxKeep > 0) prune(filePath, versions, maxKeep);
    if (!writeIndex(filePath, versions)) return {};
    return rec;
}

void VersionStore::prune(const QString& filePath, QVector<VersionRecord>& versions,
                         int maxKeep) const {
    if (maxKeep <= 0) return;

    // anchor 不占 maxKeep 名额。
    QVector<int> normalIdx;
    for (int i = 0; i < versions.size(); ++i) {
        if (!versions.at(i).isAnchor) normalIdx.append(i);
    }

    QHash<QString, QString> branchById;
    for (const VersionRecord& v : versions) branchById.insert(v.id, v.branch);

    const int keepCount = qMin(maxKeep, normalIdx.size());

    // 只有“跨分支父”或“合并提交的父”才需要保留内容作为锚点；
    // 线性链上的直接前驱正常裁剪，否则 maxKeep 会被锚点撑大（保持 v3 语义）。
    QSet<QString> referencedByRetained;
    for (int k = 0; k < keepCount; ++k) {
        const VersionRecord& retained = versions.at(normalIdx.at(k));
        for (const QString& p : retained.parents) {
            referencedByRetained.insert(p);
            const bool crossBranch = branchById.contains(p) && branchById.value(p) != retained.branch;
            if (retained.isMerge || crossBranch) {
                // 父版本若已被裁到名额外，转为锚点保留。
                for (int j = maxKeep; j < normalIdx.size(); ++j) {
                    if (versions.at(normalIdx.at(j)).id == p) {
                        versions[normalIdx.at(j)].isAnchor = true;
                    }
                }
            }
        }
    }

    QSet<int> removeIdx;
    for (int k = maxKeep; k < normalIdx.size(); ++k) {
        const int idx = normalIdx.at(k);
        if (!versions.at(idx).isAnchor) removeIdx.insert(idx);
    }
    // 清理不再被保留版本引用的旧锚点。
    for (int i = 0; i < versions.size(); ++i) {
        if (versions.at(i).isAnchor && !referencedByRetained.contains(versions.at(i).id)) {
            removeIdx.insert(i);
        }
    }

    QVector<VersionRecord> kept;
    QSet<QString> removedIds;
    for (int i = 0; i < versions.size(); ++i) {
        if (removeIdx.contains(i)) {
            removedIds.insert(versions.at(i).id);
        } else {
            kept.append(versions.at(i));
        }
    }
    for (const QString& id : removedIds) {
        QFile::remove(QDir(docDir(filePath)).absoluteFilePath(id + QStringLiteral(".tex")));
    }
    versions = kept;
}

QVector<VersionRecord> VersionStore::list(const QString& filePath) const {
    QVector<VersionRecord> versions = readIndex(filePath);
    // 稳定排序：时间戳相同（同一毫秒创建）时保持 index 中的创建顺序。
    std::stable_sort(versions.begin(), versions.end(),
                     [](const VersionRecord& a, const VersionRecord& b) {
                         return a.timestampMs > b.timestampMs;
                     });
    return versions;
}

VersionRecord VersionStore::get(const QString& filePath, const QString& id) const {
    const QVector<VersionRecord> versions = readIndex(filePath);
    for (const VersionRecord& v : versions) {
        if (v.id != id) continue;
        VersionRecord rec = v;
        QFile f(QDir(docDir(filePath)).absoluteFilePath(id + QStringLiteral(".tex")));
        if (!f.open(QIODevice::ReadOnly)) return {};
        rec.source = QString::fromUtf8(f.readAll());
        f.close();
        return rec;
    }
    return {};
}

bool VersionStore::remove(const QString& filePath, const QString& id) const {
    QVector<VersionRecord> versions = readIndex(filePath);
    bool found = false;
    for (int i = 0; i < versions.size(); ++i) {
        if (versions.at(i).id == id) {
            versions.removeAt(i);
            found = true;
            break;
        }
    }
    if (!found) return false;
    QFile::remove(QDir(docDir(filePath)).absoluteFilePath(id + QStringLiteral(".tex")));
    return writeIndex(filePath, versions);
}

bool VersionStore::clear(const QString& filePath) const {
    const QVector<VersionRecord> versions = readIndex(filePath);
    for (const VersionRecord& v : versions) {
        QFile::remove(QDir(docDir(filePath)).absoluteFilePath(v.id + QStringLiteral(".tex")));
    }
    return writeIndex(filePath, {});
}

QStringList VersionStore::branches(const QString& filePath) const {
    QStringList result;
    for (const VersionRecord& v : list(filePath)) {
        if (v.isAnchor) continue;  // 锚点只是留存内容，不作为活跃分支
        const QString b = v.branch.isEmpty() ? QStringLiteral("main") : v.branch;
        if (!result.contains(b)) result.append(b);
    }
    return result;
}

QVector<VersionRecord> VersionStore::heads(const QString& filePath) const {
    QVector<VersionRecord> result;
    for (const VersionRecord& v : list(filePath)) {
        if (v.isAnchor) continue;
        bool found = false;
        for (const VersionRecord& h : result) {
            if (h.branch == v.branch) {
                found = true;
                break;
            }
        }
        if (!found) result.append(v);
    }
    return result;
}

QVector<VersionRecord> VersionStore::children(const QString& filePath,
                                              const QString& parentId) const {
    QVector<VersionRecord> result;
    for (const VersionRecord& v : list(filePath)) {
        if (v.parents.contains(parentId)) result.append(v);
    }
    return result;
}

VersionRecord VersionStore::createMerge(const QString& filePath, const QString& mergedSource,
                                        const QString& label, const QString& localId,
                                        const QString& remoteId, int maxKeep) {
    const VersionRecord local = get(filePath, localId);
    const QString branch = local.id.isEmpty() ? QStringLiteral("main") : local.branch;
    return createImpl(filePath, mergedSource, label, maxKeep,
                      QStringList{localId, remoteId}, branch, true);
}

} // namespace paper
