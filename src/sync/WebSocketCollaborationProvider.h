#pragma once

#include "Collaboration.h"
#include "CrdtDocument.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

class QJsonObject;
class QTimer;
class QWebSocket;

namespace paper::sync {

/** WebSocket 协作后端连接参数。 */
struct WebSocketConfig {
    QString serverUrl;      // 例如 ws://127.0.0.1:8787 或 wss://...
    QString token;          // Bearer token，可空
    QString userId;
    QString displayName;
    QString color = QStringLiteral("#4f8cff");
    int timeoutMs = 15000;
    bool ignoreSslErrors = false;
};

/**
 * 通过 QtWebSockets 与协作服务实时交互。
 *
 * v5.7 协议：
 * - 连接时把 resumeSeq 作为 `since` 查询参数，服务端 hello 直接携带
 *   snapshot + 快照之后的尾部 ops，避免“先抬 seq 再拉增量”造成的窗口丢失；
 * - 本地 ops 提交带 ack=true，服务端回 ack 后客户端才能确认已落库；
 * - 客户端可定期上传快照（baseSeq = 当前已应用 seq），服务端 CAS 失败时
 *   回 error(code=stale_snapshot)，客户端 resync() 重新取快照基线；
 * - 兼容旧服务端：hello 不含 ops 字段时，客户端主动发 hello since 拉增量。
 */
class WebSocketCollaborationProvider : public QObject {
    Q_OBJECT
public:
    explicit WebSocketCollaborationProvider(WebSocketConfig config, QObject* parent = nullptr);
    ~WebSocketCollaborationProvider() override;

    WebSocketCollaborationProvider(const WebSocketCollaborationProvider&) = delete;
    WebSocketCollaborationProvider& operator=(const WebSocketCollaborationProvider&) = delete;

    // 建立连接；docId 用于房间隔离；sinceSeq 用于首次连接补增量。
    void connectToRoom(const QString& docId, qint64 sinceSeq = 0);
    void disconnectFromRoom();

    bool isConnected() const;
    QString name() const;
    qint64 resumeSeq() const { return resumeSeq_; }
    bool isIdle() const { return pendingOps_ <= 0; }

    // 发送本地 CRDT 操作（非阻塞，未连接时入队）。
    void submitOperations(const QVector<paper::CrdtOperation>& ops);
    // 发布 presence（非阻塞）。
    void publishPresence(const Presence& presence);

    // 上传快照（baseSeq 必须等于当前已应用 seq）；未连接时返回 false。
    bool uploadSnapshot(const QString& text, qint64 baseSeq);
    // 主动请求 since 之后的增量（用于分页或补齐）。
    void requestOperationsSince(qint64 since);
    // 丢弃本地基线，重新连接并让服务端下发快照。
    void resync();

signals:
    void connected();
    void disconnected(const QString& reason);
    void opsReceived(const QVector<paper::CrdtOperation>& ops, qint64 seq, const QString& fromUserId);
    void presenceReceived(const QVector<Presence>& presence);
    void snapshotReceived(const QString& text, qint64 seq);
    void operationsAcknowledged(qint64 seq);
    void baselineUpdated(qint64 seq);
    void snapshotRejected(qint64 latestSeq);
    void errorOccurred(const QString& message);

private slots:
    void onConnected();
    void onDisconnected();
    void onTextMessageReceived(const QString& message);
    void onError(QAbstractSocket::SocketError error);
    void onReconnectTimer();

private:
    void openSocket();
    void sendJson(const QJsonObject& obj);
    void enqueueOrSend(const QJsonObject& obj);
    void flushPending();
    void handleHello(const QJsonObject& obj);
    void handleOps(const QJsonObject& obj);
    void handlePresence(const QJsonObject& obj);
    void handleAck(const QJsonObject& obj);
    void handleSnapshotNotice(const QJsonObject& obj);
    void handleServerError(const QJsonObject& obj);
    void scheduleReconnect();
    QUrl buildUrl() const;

    WebSocketConfig config_;
    QString docId_;
    qint64 resumeSeq_ = 0;          // 已应用的最后一个 seq
    QWebSocket* socket_ = nullptr;
    QTimer* reconnectTimer_ = nullptr;
    int reconnectDelayMs_ = 500;    // 指数退避，成功连接后重置
    bool intentionalDisconnect_ = false;
    QVector<QByteArray> pendingFrames_;
    QVector<int> pendingBatchSizes_;  // 每个未 ack 批次的 op 数
    qint64 pendingOps_ = 0;
    qint64 lastSnapshotBaseSeq_ = -1;
};

}  // namespace paper::sync