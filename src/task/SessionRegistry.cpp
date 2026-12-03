#include "SessionRegistry.h"

#include <QFileInfo>

#include <utility>

namespace paper {
namespace task {

SessionRegistry::SessionRegistry(int maxSessions)
    : m_maxSessions(maxSessions > 0 ? maxSessions : kMaxSessions) {}

SessionRegistry::~SessionRegistry() = default;

DocumentSession* SessionRegistry::session(int id) const {
    const auto it = m_sessions.find(id);
    return it == m_sessions.end() ? nullptr : it->second.get();
}

DocumentSession* SessionRegistry::active() const {
    return session(m_activeId);
}

DocumentSession* SessionRegistry::leastRecentlyUsed() const {
    DocumentSession* victim = nullptr;
    for (const auto& entry : m_sessions) {
        DocumentSession* candidate = entry.second.get();
        if (!victim || candidate->lastUsedMs() < victim->lastUsedMs()) victim = candidate;
    }
    return victim;
}

DocumentSession* SessionRegistry::mostRecentlyUsed() const {
    DocumentSession* newest = nullptr;
    for (const auto& entry : m_sessions) {
        DocumentSession* candidate = entry.second.get();
        if (!newest || candidate->lastUsedMs() > newest->lastUsedMs()) newest = candidate;
    }
    return newest;
}

DocumentSession* SessionRegistry::findByPath(const QString& path) const {
    if (path.isEmpty()) return nullptr;
    const QString normalized = QFileInfo(path).absoluteFilePath();
    for (const auto& entry : m_sessions) {
        DocumentSession* candidate = entry.second.get();
        if (QFileInfo(candidate->path()).absoluteFilePath() == normalized) return candidate;
    }
    return nullptr;
}

DocumentSession* SessionRegistry::open(const QString& path, QString* error,
                                       const QString& kind) {
    if (path.isEmpty()) {
        if (error) *error = QStringLiteral("empty document path");
        return nullptr;
    }

    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    if (DocumentSession* existing = findByPath(absolutePath)) {
        existing->touch();
        setActive(existing->id());
        return existing;
    }

    if (count() >= m_maxSessions) {
        DocumentSession* victim = leastRecentlyUsed();
        if (victim) close(victim->id());
    }

    const int id = m_nextId++;
    auto session = std::make_unique<DocumentSession>(id, absolutePath, kind);
    DocumentSession* raw = session.get();
    m_sessions.emplace(id, std::move(session));
    {
        SwitchGuard guard(m_switching);
        m_activeId = id;
        raw->touch();
    }
    return raw;
}

bool SessionRegistry::close(int id) {
    const auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return false;
    {
        SwitchGuard guard(m_switching);
        m_sessions.erase(it);
        if (m_activeId == id) {
            m_activeId = 0;
            if (DocumentSession* next = mostRecentlyUsed()) m_activeId = next->id();
        }
    }
    return true;
}

void SessionRegistry::closeAll() {
    SwitchGuard guard(m_switching);
    m_sessions.clear();
    m_activeId = 0;
}

bool SessionRegistry::setActive(int id) {
    const auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return false;
    {
        SwitchGuard guard(m_switching);
        m_activeId = id;
        it->second->touch();
    }
    return true;
}

QVector<DocumentSession*> SessionRegistry::sessions() const {
    QVector<DocumentSession*> result;
    result.reserve(static_cast<qsizetype>(m_sessions.size()));
    for (const auto& entry : m_sessions) result.append(entry.second.get());
    return result;
}

QVector<int> SessionRegistry::sessionIds() const {
    QVector<int> result;
    result.reserve(static_cast<qsizetype>(m_sessions.size()));
    for (const auto& entry : m_sessions) result.append(entry.first);
    return result;
}

} // namespace task
} // namespace paper
