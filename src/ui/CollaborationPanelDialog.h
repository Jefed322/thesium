#pragma once

#include "../sync/HttpCollaborationProvider.h"

#include <QDialog>
#include <QString>

class QLabel;
class QTableWidget;
class QPushButton;
class QTabWidget;

namespace paper {

/**
 * v5.8 协作面板：把 v5.7 服务端的房间、presence、指标、审计能力暴露给用户。
 * 只读展示，不在此处修改 token 或删除房间；配置仍走设置页，避免误操作。
 */
class CollaborationPanelDialog : public QDialog {
    Q_OBJECT

public:
    CollaborationPanelDialog(const paper::sync::CollaborationConfig& config,
                             const QString& docId, QWidget* parent = nullptr);

signals:
    void openSettingsRequested();

private:
    void refresh();
    void refreshPresence();
    void refreshAdmin();
    void setStatus(const QString& text, bool error = false);
    static QString formatTime(qint64 ms);

    paper::sync::CollaborationConfig m_config;
    QString m_docId;
    QLabel* m_connectionLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QTableWidget* m_presenceTable = nullptr;
    QTableWidget* m_roomsTable = nullptr;
    QTableWidget* m_auditTable = nullptr;
    QLabel* m_metricsLabel = nullptr;
    QPushButton* m_refreshButton = nullptr;
};

}  // namespace paper