#include "WorkspaceState.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace paper {
namespace task {

DocumentTabState WorkspaceState::tabState(int documentId) const {
    return tabs.value(documentId);
}

void WorkspaceState::setTabState(int documentId, const DocumentTabState& state) {
    tabs.insert(documentId, state);
    if (!openDocumentIds.contains(documentId)) openDocumentIds.append(documentId);
}

void WorkspaceState::clear() {
    openDocumentIds.clear();
    tabs.clear();
    activeDocumentId = 0;
    lastOpenAt = 0;
}

QString WorkspaceState::toJson() const {
    QJsonArray ids;
    for (int id : openDocumentIds) ids.append(id);

    QJsonObject tabsObject;
    for (auto it = tabs.constBegin(); it != tabs.constEnd(); ++it) {
        QJsonObject tab;
        tab.insert(QStringLiteral("mode"), it.value().mode);
        tab.insert(QStringLiteral("sourceCursor"), it.value().sourceCursor);
        tab.insert(QStringLiteral("viewCursor"), it.value().viewCursor);
        tab.insert(QStringLiteral("lastOpenAt"), static_cast<double>(it.value().lastOpenAt));
        tabsObject.insert(QString::number(it.key()), tab);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("openDocumentIds"), ids);
    root.insert(QStringLiteral("activeDocumentId"), activeDocumentId);
    root.insert(QStringLiteral("lastOpenAt"), static_cast<double>(lastOpenAt));
    root.insert(QStringLiteral("tabs"), tabsObject);

    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

WorkspaceState WorkspaceState::fromJson(const QString& json) {
    WorkspaceState state;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isObject()) return state;

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt() != 1) return state;

    const QJsonArray ids = root.value(QStringLiteral("openDocumentIds")).toArray();
    for (const QJsonValue& value : ids) {
        const int id = value.toInt();
        if (id > 0 && !state.openDocumentIds.contains(id)) state.openDocumentIds.append(id);
    }

    state.activeDocumentId = root.value(QStringLiteral("activeDocumentId")).toInt();
    state.lastOpenAt = static_cast<qint64>(
        root.value(QStringLiteral("lastOpenAt")).toDouble());

    const QJsonObject tabsObject = root.value(QStringLiteral("tabs")).toObject();
    for (auto it = tabsObject.constBegin(); it != tabsObject.constEnd(); ++it) {
        bool ok = false;
        const int id = it.key().toInt(&ok);
        if (!ok || id <= 0 || !it.value().isObject()) continue;
        const QJsonObject tab = it.value().toObject();
        DocumentTabState tabState;
        tabState.mode = tab.value(QStringLiteral("mode")).toString();
        if (tabState.mode.isEmpty()) tabState.mode = QStringLiteral("source");
        tabState.sourceCursor = tab.value(QStringLiteral("sourceCursor")).toInt();
        tabState.viewCursor = tab.value(QStringLiteral("viewCursor")).toInt();
        tabState.lastOpenAt = static_cast<qint64>(
            tab.value(QStringLiteral("lastOpenAt")).toDouble());
        state.tabs.insert(id, tabState);
    }

    return state;
}

} // namespace task
} // namespace paper
