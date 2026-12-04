#pragma once

#include "CompileService.h"

#include <QVector>

namespace paper {

struct LintIssue {
    CompileError error;
    QString advice; // 中文解释与解决建议
};

/** 输入时增量诊断：复用编译建议文案，使 IDE 中的提示与普通用户可操作的建议一致。 */
class LiveLinter {
public:
    static QVector<LintIssue> lint(const QString& source);
};

} // namespace paper
