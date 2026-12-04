#pragma once

#include <QString>
#include <QVector>

namespace paper {

struct FoldRange {
    int startLine = 0; // 1-based
    int endLine = 0;   // 1-based, inclusive
    QString summary;
};

/** 基于 AST 环境节点的代码折叠区间计算；对未闭合环境降级为文本配对。 */
class CodeFolding {
public:
    static QVector<FoldRange> ranges(const QString& source);
};

} // namespace paper
