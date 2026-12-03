#include "RevisionModel.h"

#include <algorithm>

namespace paper {
namespace {

bool structurallySensitive(const QString& line) {
    if (line.contains(QStringLiteral("\\begin{tabular}"))
        || line.contains(QStringLiteral("\\begin{tikzpicture}"))
        || line.contains(QStringLiteral("\\newcommand"))
        || line.contains(QStringLiteral("\\includegraphics"))) return true;
    int depth = 0;
    for (int i = 0; i < line.size(); ++i) {
        if (line.at(i) == QLatin1Char('\\')) { ++i; continue; }
        if (line.at(i) == QLatin1Char('{')) ++depth;
        else if (line.at(i) == QLatin1Char('}')) --depth;
    }
    return depth != 0;
}

} // namespace

QVector<RevisionHunk> RevisionModel::build(const QString& before, const QString& after) {
    const QVector<DiffLine> lines = TextDiff::diff(before, after);
    QVector<RevisionHunk> hunks;
    RevisionHunk pending;
    bool hasPending = false;
    int consumedOld = 0; // 已处理的旧文本行数

    auto flush = [&]() {
        if (!hasPending) return;
        if (pending.oldLines.isEmpty() && pending.newLines.isEmpty()) {
            hasPending = false;
            return;
        }
        for (const QString& l : pending.oldLines) {
            if (structurallySensitive(l)) {
                pending.canApply = false;
                pending.reason = QStringLiteral("差异涉及表格/公式/宏定义等结构，请在源码中手动合并");
                break;
            }
        }
        for (const QString& l : pending.newLines) {
            if (structurallySensitive(l)) {
                pending.canApply = false;
                pending.reason = QStringLiteral("差异涉及表格/公式/宏定义等结构，请在源码中手动合并");
                break;
            }
        }
        pending.oldCount = pending.oldLines.size();
        hunks.append(pending);
        pending = RevisionHunk();
        hasPending = false;
    };

    for (const DiffLine& line : lines) {
        if (line.type == DiffLineType::Context) {
            flush();
            consumedOld = qMax(consumedOld, line.oldLine);
        } else if (line.type == DiffLineType::Removed) {
            if (!hasPending) {
                pending.oldStart = qMax(0, line.oldLine - 1);
                hasPending = true;
            }
            pending.oldLines.append(line.text);
            consumedOld = qMax(consumedOld, line.oldLine);
        } else {
            if (!hasPending) {
                pending.oldStart = qBound(0, consumedOld, before.count(QLatin1Char('\n')));
                hasPending = true;
            }
            pending.newLines.append(line.text);
        }
    }
    flush();
    return hunks;
}

QString RevisionModel::apply(const QString& before, const QVector<RevisionHunk>& hunks) {
    QStringList oldLines = before.split(QLatin1Char('\n'));
    QVector<RevisionHunk> sorted = hunks;
    std::sort(sorted.begin(), sorted.end(), [](const RevisionHunk& a, const RevisionHunk& b) {
        return a.oldStart < b.oldStart;
    });

    QStringList out;
    int cursor = 0;
    for (const RevisionHunk& h : sorted) {
        const int start = qBound(cursor, h.oldStart, oldLines.size());
        out.append(oldLines.mid(cursor, start - cursor));
        if (h.accepted && h.canApply) out.append(h.newLines);
        else out.append(oldLines.mid(start, h.oldCount));
        cursor = qMin(oldLines.size(), start + h.oldCount);
    }
    out.append(oldLines.mid(cursor));
    return out.join(QLatin1Char('\n'));
}

} // namespace paper
