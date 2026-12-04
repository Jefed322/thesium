#pragma once

#include "BibEntry.h"

#include <QList>
#include <QString>

namespace PaperStudio::Bib {

/** 参考文献导出器：BibTeX / RIS / EndNote(.enw) 三种格式。 */
class ReferenceExporter {
public:
    enum class Format { Bib, Ris, Enw };

    static QString exportText(const QList<BibEntry>& entries, Format format);
    static QString writeRis(const QList<BibEntry>& entries);
    static QString writeEnw(const QList<BibEntry>& entries);
    static QString writeBibSelection(const QList<BibEntry>& entries);
    static QString formatName(Format format);
    static QString fileSuffix(Format format);
};

} // namespace PaperStudio::Bib
