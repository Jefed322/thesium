#pragma once

#include <QString>
#include <QStringList>

#include "LocalLibrary.h"

namespace paper {

/** 生成 citation 悬停卡片的富文本（QToolTip 可直接显示）。 */
QString citationCardHtml(const QStringList& keys,
                         const PaperStudio::Bib::LocalLibrary& library);

} // namespace paper
