#pragma once

#include "CrdtDocument.h"
#include "Collaboration.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QString>
#include <QUrlQuery>
#include <QVector>

class QNetworkAccessManager;

namespace paper::sync {

/** HTTP 协作后端连接参数。 */
struct CollaborationConfig {
    QString serverUrl;      // 例如 http://127.0.0.1:8080
    QString token;          // Bearer token，可空
    QString userId;
    QString displayName;
    QString color = QStringLiteral("#4f8cff");
    int timeoutMs = 15000;
    bool ignoreSslErrors = false;
};

/**
 * 通过 HTTP 与协作服务交互：健康检查、presence、CRDT 操作收发与快照同步。
 * 所有请求在配置 token 时携带 Authorization: Bearer <token>。
 * v5.7 起额外暴露房间、指标、审计等管理接口，供协作面板使用。
 */
class HttpCollaborationProvider {
public:
    explicit HttpCollaborationProvider(CollaborationConfig config);
    ~HttpCollaborationProvider();

    HttpCollaborationProvider(const HttpCollaborationProvider&) = delete;
    HttpCollaborationProvider& operator=(const HttpCollaborationProvider&) = delete;

    QString name() const;

    bool ping();                                          // GET /api/health
    void publishPresence(const Presence& presence);        // POST /api/presence
    QVector<Presence> listPresence();                      // GET  /api/presence?doc=<userId>
    QVector<Presence> listPresence(const QString& docId, QString* error = nullptr);
    qint64 submitOperations(const QString& docId,
                            const QVector<paper::CrdtOperation>& ops);  // POST /api/ops
    QVector<paper::CrdtOperation> fetchOperations(
        const QString& docId, qint64 sinceSeq, qint64* latestSeq = nullptr);  // GET /api/ops
    bool uploadSnapshot(const QString& docId, const QString& text,
                        qint64 baseSeq);                   // POST /api/snapshot
    bool downloadSnapshot(const QString& docId, QString* text,
                          qint64* seq);                    // GET  /api/snapshot

    /** 管理员接口；失败时 error 返回服务端错误或 HTTP 状态。 */
    QJsonObject fetchRooms(QString* error = nullptr);       // GET /api/rooms
    QJsonObject fetchMetrics(QString* error = nullptr);     // GET /api/metrics
    QJsonArray fetchAudit(const QString& docId, int limit = 100,
                          QString* error = nullptr);        // GET /api/audit

private:
    CollaborationConfig config_;
    QNetworkAccessManager* nam_ = nullptr;

    QNetworkRequest makeRequest(const QString& path, const QUrlQuery& query,
                                bool jsonContentType) const;
    QJsonObject getObject(const QString& path, const QUrlQuery& query,
                          QString* error) const;
};

}  // namespace paper::sync