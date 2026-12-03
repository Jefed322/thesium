#pragma once

#include <QString>

namespace paper {

struct TextStats {
    int words = 0;
    int characters = 0;
    int estimatedPages = 1;
};

/** LaTeX 源码的简单统计：剥离命令与注释后统计中英文词/字数。 */
class TextStatistics {
public:
    static TextStats count(const QString& latexSource);
};

} // namespace paper
