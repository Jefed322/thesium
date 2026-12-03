#pragma once

#include <QString>
#include <QVector>

namespace paper {

struct SpellIssue {
    int start = 0;    // 文本中的字符 offset
    int length = 0;
    QString word;
};

/**
 * 轻量英文拼写提示：只读分析，不修改源码或 SourceMap。
 * 词典缺失、中文段落、数学公式与 LaTeX 命令名自动跳过；默认资源为可插拔词表。
 */
class SpellCheckService {
public:
    static bool available();
    static QVector<SpellIssue> checkEnglish(const QString& text);
};

} // namespace paper
