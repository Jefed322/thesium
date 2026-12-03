#pragma once

#include <QList>

#include "BibEntry.h"

namespace PaperStudio {
namespace Bib {

/**
 * 随程序内置的少量演示文献条目。
 *
 * 目的：避免新用户打开示例文档时因 nature2020 / zhang2023 这类演示 key
 * 断链而被模态弹窗打断。条目只在活动库中缺失时按 key 幂等补齐；
 * 同 key 的用户条目永远优先，不会被覆盖。
 */
class SeedLibrary {
public:
    static QList<BibEntry> entries();
};

} // namespace Bib
} // namespace PaperStudio
