#include "SyncTexParser.h"
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace paper {

namespace {
constexpr double kScaled = 65536.0;
}

SyncTexParser::SyncTexParser() = default;

bool SyncTexParser::parseFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    parseText(QString::fromUtf8(f.readAll()));
    return !m_points.isEmpty();
}

void SyncTexParser::parseText(const QString& text) {
    m_points.clear();

    // [page,row:line,column —— row=源码行, line=PDF y(scaled), column=PDF x(scaled)
    static const QRegularExpression rec(
        QStringLiteral("[\\(\\[\\$ghlrk](\\d+),(\\d+):(\\d+),(\\d+)"));

    QSet<QString> seen;
    for (QRegularExpressionMatchIterator it = rec.globalMatch(text); it.hasNext();) {
        auto m = it.next();
        const int page = m.captured(1).toInt();
        const int line = m.captured(2).toInt();
        const double y = m.captured(3).toDouble() / kScaled;
        const double x = m.captured(4).toDouble() / kScaled;
        const QString key = QStringLiteral("%1:%2:%3:%4")
            .arg(page).arg(line).arg(m.captured(4)).arg(m.captured(3));
        if (seen.contains(key)) continue;
        seen.insert(key);
        SyncPoint p;
        p.page = page; p.line = line; p.x = x; p.y = y;
        m_points.append(p);
    }

    std::sort(m_points.begin(), m_points.end(), [](const SyncPoint& a, const SyncPoint& b) {
        if (a.page != b.page) return a.page < b.page;
        if (a.line != b.line) return a.line < b.line;
        if (a.y != b.y) return a.y < b.y;
        return a.x < b.x;
    });
    rebuildIndex();
}

void SyncTexParser::rebuildIndex() {
    m_byLine.clear();
    m_byPage.clear();
    for (int i = 0; i < m_points.size(); ++i) {
        m_byLine[m_points[i].line].append(i);
        m_byPage[m_points[i].page].append(i);
    }
}

const SyncPoint* SyncTexParser::forward(int line) const {
    auto it = m_byLine.constFind(line);
    if (it == m_byLine.constEnd()) {
        int nearest = -1, best = INT_MAX;
        for (auto i = m_byLine.constBegin(); i != m_byLine.constEnd(); ++i) {
            const int d = qAbs(i.key() - line);
            if (d < best) { best = d; nearest = i.key(); }
        }
        if (nearest < 0) return nullptr;
        it = m_byLine.constFind(nearest);
    }
    // 取该行 y 最大（最靠下）的点，避开 \begin{env} 与首行共享锚点的歧义
    const SyncPoint* best = nullptr;
    for (int idx : it.value()) {
        if (!best || m_points[idx].y > best->y ||
            (m_points[idx].y == best->y && m_points[idx].x > best->x)) {
            best = &m_points[idx];
        }
    }
    return best;
}

const SyncPoint* SyncTexParser::backward(int page, double x, double y) const {
    auto it = m_byPage.constFind(page);
    if (it == m_byPage.constEnd()) return nullptr;
    const SyncPoint* best = nullptr;
    double bestDist = std::numeric_limits<double>::max();
    for (int idx : it.value()) {
        const double dx = m_points[idx].x - x;
        const double dy = m_points[idx].y - y;
        const double d = dx * dx + dy * dy;
        if (d < bestDist) { bestDist = d; best = &m_points[idx]; }
    }
    return best;
}

} // namespace paper
