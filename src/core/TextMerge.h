#pragma once

#include <QString>
#include <QVector>

namespace paper {

/** 三方合并中的一个冲突块。行号为“结果文本”中的 1-based 行号（含冲突标记行）。 */
struct MergeConflict {
    int startLine = 0;  // 1-based，结果文本中的行号
    int endLine = 0;
    QString baseText;   // 共同祖先对应片段
    QString localText;  // 本地版本对应片段
    QString remoteText; // 远端版本对应片段
};

struct MergeResult {
    QString text;                     // 合并结果（冲突处含冲突标记）
    bool hasConflict = false;
    QVector<MergeConflict> conflicts;
};

/**
 * 基于行的三方合并（diff3）。
 *
 * 思路：用 LCS 分别求出 base→local、base→remote 的匹配行对；
 * 以“双方都匹配 base 行”的同步点切分块，块内按
 *   local==remote / local==base / remote==base / 其它（冲突）
 * 四种规则解析。超过 TextDiff::kMaxLcsLines 时整段降级为冲突。
 */
class TextMerge {
public:
    static MergeResult mergeThreeWay(const QString& base, const QString& local,
                                     const QString& remote);
};

} // namespace paper
