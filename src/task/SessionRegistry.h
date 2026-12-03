#pragma once

#include "DocumentSession.h"

#include <QString>
#include <QVector>

#include <map>
#include <memory>

namespace paper {
namespace task {

/**
 * 管理已打开文档会话的注册表：按 id 索引，最多 maxSessions 个，
 * 超出容量时淘汰最久未使用的会话（LRU）。
 */
class SessionRegistry {
public:
    static constexpr int kMaxSessions = 8;

    explicit SessionRegistry(int maxSessions = kMaxSessions);
    ~SessionRegistry();

    SessionRegistry(const SessionRegistry&) = delete;
    SessionRegistry& operator=(const SessionRegistry&) = delete;

    /** 打开路径；若已打开则直接激活。超出容量按 LRU 关闭最旧会话。 */
    DocumentSession* open(const QString& path, QString* error = nullptr,
                          const QString& kind = QString());
    bool close(int id);
    void closeAll();

    DocumentSession* active() const;
    DocumentSession* session(int id) const;
    bool setActive(int id);

    DocumentSession* findByPath(const QString& path) const;
    QVector<DocumentSession*> sessions() const;
    QVector<int> sessionIds() const;
    int count() const { return static_cast<int>(m_sessions.size()); }
    int maxSessions() const { return m_maxSessions; }

    /** 切换过程中的守卫标志；外部组件可据此跳过光标/模式回写。 */
    bool isSwitching() const { return m_switching; }

private:
    struct SwitchGuard {
        bool& flag;
        explicit SwitchGuard(bool& target) : flag(target) { flag = true; }
        ~SwitchGuard() { flag = false; }
        SwitchGuard(const SwitchGuard&) = delete;
        SwitchGuard& operator=(const SwitchGuard&) = delete;
    };

    DocumentSession* leastRecentlyUsed() const;
    DocumentSession* mostRecentlyUsed() const;

    std::map<int, std::unique_ptr<DocumentSession>> m_sessions;
    int m_activeId = 0;
    int m_maxSessions = kMaxSessions;
    int m_nextId = 1;
    bool m_switching = false;
};

} // namespace task
} // namespace paper
