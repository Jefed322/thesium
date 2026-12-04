#pragma once

#include <QString>

namespace paper {

/** 一个 Unicode 符号对应的 LaTeX 写法。removable 表示不可见字符，应直接删除。 */
struct SymbolFix {
    QString latex;
    bool removable = false;

    bool valid() const { return removable || !latex.isEmpty(); }
};

/** 编译缺字与中文解决建议共用的符号映射表。 */
class CompileSymbolMap {
public:
    static SymbolFix fix(const QString& upperHexCodepoint);
    /** 供建议面板展示：数学符号返回 $...$，不可见字符返回删除提示。 */
    static QString displayReplacement(const QString& upperHexCodepoint,
                                      bool* removable = nullptr);
};

} // namespace paper
