#include "CollaborationPanelDialog.h"
#include "ui/Theme.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace paper {

namespace {

QString textOf(const QJsonObject& obj, const QStringList& keys) {
    for (const QString& key : keys) {
        const QJsonValue value = obj.value(key);
        if (value.isString()) return value.toString();
        if (value.isDouble()) return QString::number(value.toDouble(), 'g', 12);
        if (value.isBool()) return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    return {};
}

QTableWidget* makeTable(const QStringList& headers, QWidget* parent) {
    auto* table = new QTableWidget(parent);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    return table;
}

void appendRow(QTableWidget* table, const QStringList& values) {
    const int row = table->rowCount();
    table->insertRow(row);
    for (int i = 0; i < values.size() && i < table->columnCount(); ++i) {
        table->setItem(row, i, new QTableWidgetItem(values.at(i)));
    }
}

}  // namespace

CollaborationPanelDialog::CollaborationPanelDialog(
    const paper::sync::CollaborationConfig& config, const QString& docId, QWidget* parent)
    : QDialog(parent), m_config(config), m_docId(docId) {
    setWindowTitle(QStringLiteral("协作房间"));
    resize(820, 560);

    auto* root = new QVBoxLayout(this);
    m_connectionLabel = new QLabel(this);
    m_connectionLabel->setObjectName(QStringLiteral("collabConnectionLabel"));
    m_connectionLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_connectionLabel);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("collabStatusLabel"));
    m_statusLabel->setWordWrap(true);
    root->addWidget(m_statusLabel);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("collabTabs"));

    m_presenceTable = makeTable(
        {QStringLiteral("用户"), QStringLiteral("昵称"), QStringLiteral("光标"),
         QStringLiteral("最后活跃")}, tabs);
    m_presenceTable->setObjectName(QStringLiteral("collabPresenceTable"));
    tabs->addTab(m_presenceTable, QStringLiteral("在线成员"));

    m_roomsTable = makeTable(
        {QStringLiteral("房间"), QStringLiteral("ops"), QStringLiteral("presence"),
         QStringLiteral("快照 seq")}, tabs);
    m_roomsTable->setObjectName(QStringLiteral("collabRoomsTable"));
    tabs->addTab(m_roomsTable, QStringLiteral("房间（admin）"));

    auto* metricsPage = new QWidget(tabs);
    auto* metricsLayout = new QVBoxLayout(metricsPage);
    m_metricsLabel = new QLabel(metricsPage);
    m_metricsLabel->setObjectName(QStringLiteral("collabMetricsLabel"));
    m_metricsLabel->setWordWrap(true);
    m_metricsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    metricsLayout->addWidget(m_metricsLabel);
    metricsLayout->addStretch(1);
    tabs->addTab(metricsPage, QStringLiteral("指标（admin）"));

    m_auditTable = makeTable(
        {QStringLiteral("时间"), QStringLiteral("动作"), QStringLiteral("用户"),
         QStringLiteral("详情")}, tabs);
    m_auditTable->setObjectName(QStringLiteral("collabAuditTable"));
    tabs->addTab(m_auditTable, QStringLiteral("审计（admin）"));

    root->addWidget(tabs, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_refreshButton = buttons->addButton(QStringLiteral("刷新"), QDialogButtonBox::ActionRole);
    m_refreshButton->setObjectName(QStringLiteral("collabRefreshButton"));
    auto* settings = buttons->addButton(QStringLiteral("打开设置…"), QDialogButtonBox::ActionRole);
    connect(m_refreshButton, &QPushButton::clicked, this, &CollaborationPanelDialog::refresh);
    connect(settings, &QPushButton::clicked, this, [this]() {
        emit openSettingsRequested();
        close();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    const bool configured = !m_config.serverUrl.trimmed().isEmpty();
    m_connectionLabel->setText(
        configured
            ? QStringLiteral("服务器：%1    房间：%2    用户：%3")
                  .arg(m_config.serverUrl, m_docId,
                       m_config.displayName.isEmpty() ? m_config.userId : m_config.displayName)
            : QStringLiteral("协作未配置：请先在“设置 → 协作”中填写服务器地址与 token。"));
    m_refreshButton->setEnabled(configured);
    if (configured) refresh();
}

QString CollaborationPanelDialog::formatTime(qint64 ms) {
    if (ms <= 0) return QStringLiteral("—");
    return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss"));
}

void CollaborationPanelDialog::setStatus(const QString& text, bool error) {
    m_statusLabel->setText(text);
    m_statusLabel->setStyleSheet(theme::recolor(error ? QStringLiteral("color:#b91c1c;")
                                       : QStringLiteral("color:#475569;")));
}

void CollaborationPanelDialog::refreshPresence() {
    m_presenceTable->setRowCount(0);
    QString error;
    const auto presence = paper::sync::HttpCollaborationProvider(m_config)
                              .listPresence(m_docId, &error);
    for (const auto& item : presence) {
        appendRow(m_presenceTable,
                  {item.userId,
                   item.displayName.isEmpty() ? QStringLiteral("—") : item.displayName,
                   QStringLiteral("%1 / %2").arg(item.anchorPos).arg(item.cursorPos),
                   formatTime(item.lastSeenMs)});
    }
    if (!error.isEmpty()) {
        setStatus(QStringLiteral("presence 读取失败：%1").arg(error), true);
    }
}

void CollaborationPanelDialog::refreshAdmin() {
    m_roomsTable->setRowCount(0);
    m_auditTable->setRowCount(0);

    paper::sync::HttpCollaborationProvider provider(m_config);
    QString roomsError;
    const QJsonObject roomsBody = provider.fetchRooms(&roomsError);
    if (!roomsError.isEmpty()) {
        setStatus(QStringLiteral("管理员接口不可用（%1）。请确认 token 具备 admin 权限。")
                      .arg(roomsError), true);
        m_metricsLabel->setText(QStringLiteral("需要 admin token 才能查看房间指标与审计。"));
        return;
    }

    const QJsonArray rooms = roomsBody.value(QStringLiteral("rooms")).toArray();
    for (const QJsonValue& value : rooms) {
        if (!value.isObject()) continue;
        const QJsonObject room = value.toObject();
        appendRow(m_roomsTable,
                  {textOf(room, {QStringLiteral("doc"), QStringLiteral("doc_id")}),
                   textOf(room, {QStringLiteral("ops"), QStringLiteral("opsCount")}),
                   textOf(room, {QStringLiteral("presence"), QStringLiteral("presenceCount")}),
                   textOf(room, {QStringLiteral("snapshotSeq"), QStringLiteral("latestSeq")})});
    }

    QString metricsError;
    const QJsonObject metrics = provider.fetchMetrics(&metricsError);
    if (!metricsError.isEmpty()) {
        m_metricsLabel->setText(QStringLiteral("指标读取失败：%1").arg(metricsError));
    } else {
        m_metricsLabel->setText(
            QStringLiteral("版本 %1　运行 %2 秒\n房间 %3　ops %4　presence %5　连接 %6\n"
                           "数据库 %7 字节　presence TTL %8 ms")
                .arg(textOf(metrics, {QStringLiteral("version")}),
                     textOf(metrics, {QStringLiteral("uptimeSec")}),
                     textOf(metrics, {QStringLiteral("rooms")}),
                     textOf(metrics, {QStringLiteral("totalOps")}),
                     textOf(metrics, {QStringLiteral("totalPresence")}),
                     textOf(metrics, {QStringLiteral("connections")}),
                     textOf(metrics, {QStringLiteral("dbBytes")}),
                     textOf(metrics, {QStringLiteral("presenceTtlMs")})));
    }

    QString auditError;
    const QJsonArray events = provider.fetchAudit(m_docId, 100, &auditError);
    if (!auditError.isEmpty()) {
        setStatus(QStringLiteral("审计读取失败：%1").arg(auditError), true);
        return;
    }
    for (const QJsonValue& value : events) {
        if (!value.isObject()) continue;
        const QJsonObject event = value.toObject();
        const QJsonValue createdValue = event.contains(QStringLiteral("createdAt"))
                                            ? event.value(QStringLiteral("createdAt"))
                                            : event.value(QStringLiteral("created_at"));
        const qint64 created = static_cast<qint64>(createdValue.toDouble());
        QString detail;
        const QJsonValue detailValue = event.value(QStringLiteral("detail"));
        if (detailValue.isObject()) {
            detail = QString::fromUtf8(
                QJsonDocument(detailValue.toObject()).toJson(QJsonDocument::Compact));
        } else {
            detail = detailValue.toString();
        }
        appendRow(m_auditTable,
                  {formatTime(created > 1000000000000LL ? created : created * 1000),
                   textOf(event, {QStringLiteral("action")}),
                   textOf(event, {QStringLiteral("user_id"), QStringLiteral("userId")}),
                   detail});
    }
}

void CollaborationPanelDialog::refresh() {
    setStatus(QStringLiteral("正在刷新…"));
    refreshPresence();
    refreshAdmin();
    if (m_statusLabel->text() == QStringLiteral("正在刷新…")) {
        setStatus(QStringLiteral("已刷新：在线 %1 人。")
                      .arg(m_presenceTable->rowCount()));
    }
}

}  // namespace paper