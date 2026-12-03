#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QVector>

namespace paper::sync {

/** 远端文档元数据。 */
struct RemoteFile {
    QString path;            // 相对路径，如 "thesis/main.tex"
    QByteArray content;      // 文件内容（UTF-8 文本或二进制）
    qint64 revision = 0;     // 单调递增修订号，用于冲突检测
    qint64 modifiedMs = 0;   // 远端最后修改时间
    QString etag;            // 服务端版本标识（可选）
};

/** 单个同步操作结果。 */
struct SyncResult {
    bool ok = false;
    QString message;
    QVector<QString> changedPaths;  // 本次拉取/推送影响的路径
};

/**
 * 同步后端抽象接口。真正的云盘（WebDAV / S3 / 自建服务）实现此接口即可，
 * 主程序与离线队列不依赖具体协议。所有方法同步语义，耗时调用由 SyncManager
 * 放到后台线程。
 */
class SyncProvider {
public:
    virtual ~SyncProvider() = default;

    /** 后端显示名，用于 UI。 */
    virtual QString name() const = 0;

    /** 连通性检查。 */
    virtual bool ping() = 0;

    /** 列出远端文件。 */
    virtual QVector<RemoteFile> list() = 0;

    /** 下载单个文件；找不到返回空 content 且 ok=false 通过 has 判定。 */
    virtual RemoteFile fetch(const QString& path) = 0;
    virtual bool has(const QString& path) = 0;

    /**
     * 上传文件。expectedRevision >= 0 时使用乐观锁：仅当远端修订号匹配才写入，
     * 否则返回 ok=false 并带 "conflict" 提示。
     */
    virtual SyncResult put(const QString& path, const QByteArray& content,
                           qint64 expectedRevision = -1) = 0;

    virtual bool remove(const QString& path) = 0;
};

} // namespace paper::sync
