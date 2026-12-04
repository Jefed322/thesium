#pragma once

#include <QString>
#include <QStringList>

namespace paper {

/**
 * 编译前把常见 Unicode 数学符号转换成 LaTeX 命令，避免 Latin Modern 字体缺字。
 * 只作用于编译工作副本，不修改用户源码；行号保持不变，SyncTeX 仍可定位。
 */
class UnicodeMathNormalizer {
public:
    struct Result {
        QString text;
        int replacements = 0;
        QStringList symbols;
    };

    static Result normalize(const QString& source);
};

} // namespace paper
