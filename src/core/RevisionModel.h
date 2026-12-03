#pragma once

#include "TextDiff.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

/** 一个可独立接受/拒绝的源码差异块。 */
struct RevisionHunk {
    int oldStart = 0;        // 0-based 行号
    int oldCount = 0;
    QStringList oldLines;
    QStringList newLines;
    bool accepted = false;   // true=采用新文本，false=保留旧文本
    bool canApply = true;    // false=结构歧义，只允许手动合并
    QString reason;
};

/**
 * 文档比较的块级模型：基于 TextDiff 的逐行差异生成 hunk。
 * 接受/拒绝只拼接完整源码行，不写修订标记、不改动 opaque 节点内部结构。
 */
class RevisionModel {
public:
    static QVector<RevisionHunk> build(const QString& before, const QString& after);
    /** 按 hunk 决策重建完整源码；oldStart 重叠或 canApply=false 时保持旧文本。 */
    static QString apply(const QString& before, const QVector<RevisionHunk>& hunks);
};

} // namespace paper
