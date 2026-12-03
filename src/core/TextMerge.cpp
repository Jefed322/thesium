#include "TextMerge.h"

#include "TextDiff.h"

#include <QtAlgorithms>

namespace paper {

namespace {

// 与 TextDiff 一致：text.split('\n') 会把末尾换行保留为最后一个空串，
// join('\n') 即可无损还原原文。空串视为零行，避免凭空多出一个空行。
QStringList splitLines(const QString& text) {
    if (text.isEmpty()) return {};
    return text.split(QLatin1Char('\n'));
}

/**
 * LCS 匹配：返回长度等于 base.size() 的数组，
 * result[b] >= 0 表示 base[b] 匹配 other[result[b]]，否则为 -1。
 * 回溯时优先沿“other 前进”处理平局，与 TextDiff::diff 的对齐策略保持一致。
 */
QVector<int> lcsMatches(const QStringList& base, const QStringList& other) {
    const int n = base.size();
    const int m = other.size();
    QVector<int> result(n, -1);
    if (n == 0 || m == 0) return result;

    QVector<QVector<int>> dp(n + 1, QVector<int>(m + 1, 0));
    for (int i = 1; i <= n; ++i) {
        for (int j = 1; j <= m; ++j) {
            if (base.at(i - 1) == other.at(j - 1)) {
                dp[i][j] = dp[i - 1][j - 1] + 1;
            } else {
                dp[i][j] = qMax(dp[i - 1][j], dp[i][j - 1]);
            }
        }
    }

    int i = n;
    int j = m;
    while (i > 0 && j > 0) {
        if (base.at(i - 1) == other.at(j - 1)) {
            result[i - 1] = j - 1;
            --i;
            --j;
        } else if (dp[i][j - 1] >= dp[i - 1][j]) {
            --j;
        } else {
            --i;
        }
    }
    return result;
}

/** 取闭区间 [from, to]；to < from 时返回空。 */
QStringList slice(const QStringList& lines, int from, int to) {
    QStringList seg;
    for (int i = from; i <= to && i < lines.size(); ++i) {
        seg.append(lines.at(i));
    }
    return seg;
}

/** 把多个片段顺序追加到输出列表。 */
void appendAll(QStringList& out, const QStringList& seg) {
    for (const QString& line : seg) out.append(line);
}

/** 生成一个整段冲突的降级结果。 */
MergeResult fallbackConflict(const QString& base, const QString& local,
                             const QString& remote) {
    MergeResult result;
    const QStringList localLines = splitLines(local);
    const QStringList remoteLines = splitLines(remote);

    QStringList out;
    out.append(QStringLiteral("<<<<<<< LOCAL"));
    appendAll(out, localLines);
    out.append(QStringLiteral("======="));
    appendAll(out, remoteLines);
    out.append(QStringLiteral(">>>>>>> REMOTE"));

    MergeConflict conflict;
    conflict.startLine = 1;
    conflict.endLine = out.size();
    conflict.baseText = base;
    conflict.localText = local;
    conflict.remoteText = remote;
    result.text = out.join(QLatin1Char('\n'));
    result.hasConflict = true;
    result.conflicts.append(conflict);
    return result;
}

} // namespace

MergeResult TextMerge::mergeThreeWay(const QString& base, const QString& local,
                                     const QString& remote) {
    const QStringList baseLines = splitLines(base);
    const QStringList localLines = splitLines(local);
    const QStringList remoteLines = splitLines(remote);

    // 超大文档不做 O(n*m) 的 LCS，整段作为冲突交由用户处理。
    if (baseLines.size() > TextDiff::kMaxLcsLines ||
        localLines.size() > TextDiff::kMaxLcsLines ||
        remoteLines.size() > TextDiff::kMaxLcsLines) {
        return fallbackConflict(base, local, remote);
    }

    const QVector<int> localMatch = lcsMatches(baseLines, localLines);
    const QVector<int> remoteMatch = lcsMatches(baseLines, remoteLines);

    // 同步点：双方都与 base 匹配的行，此处三份文本完全一致。
    QVector<int> syncPoints;
    for (int b = 0; b < baseLines.size(); ++b) {
        if (localMatch.at(b) >= 0 && remoteMatch.at(b) >= 0) syncPoints.append(b);
    }

    MergeResult result;
    QStringList out;

    // 处理两个同步点之间（或首尾）的未同步块。
    auto emitGap = [&](int bFrom, int bTo, int lFrom, int lTo, int rFrom, int rTo) {
        const QStringList bSeg = slice(baseLines, bFrom, bTo);
        const QStringList lSeg = slice(localLines, lFrom, lTo);
        const QStringList rSeg = slice(remoteLines, rFrom, rTo);

        if (lSeg == bSeg && rSeg == bSeg) {
            return;  // 双方都没改
        }
        if (lSeg == bSeg) {
            appendAll(out, rSeg);  // 仅远端修改
        } else if (rSeg == bSeg) {
            appendAll(out, lSeg);  // 仅本地修改
        } else if (lSeg == rSeg) {
            appendAll(out, lSeg);  // 双方改动相同
        } else {
            MergeConflict conflict;
            conflict.startLine = out.size() + 1;
            conflict.baseText = bSeg.join(QLatin1Char('\n'));
            conflict.localText = lSeg.join(QLatin1Char('\n'));
            conflict.remoteText = rSeg.join(QLatin1Char('\n'));
            out.append(QStringLiteral("<<<<<<< LOCAL"));
            appendAll(out, lSeg);
            out.append(QStringLiteral("======="));
            appendAll(out, rSeg);
            out.append(QStringLiteral(">>>>>>> REMOTE"));
            conflict.endLine = out.size();
            result.hasConflict = true;
            result.conflicts.append(conflict);
        }
    };

    int bPrev = -1;
    int lPrev = -1;
    int rPrev = -1;
    for (int b : syncPoints) {
        const int l = localMatch.at(b);
        const int r = remoteMatch.at(b);
        emitGap(bPrev + 1, b - 1, lPrev + 1, l - 1, rPrev + 1, r - 1);
        out.append(baseLines.at(b));  // 稳定行，三份一致
        bPrev = b;
        lPrev = l;
        rPrev = r;
    }
    // 最后一个同步点之后到文末的块。
    emitGap(bPrev + 1, baseLines.size() - 1,
            lPrev + 1, localLines.size() - 1,
            rPrev + 1, remoteLines.size() - 1);

    result.text = out.join(QLatin1Char('\n'));
    return result;
}

} // namespace paper
