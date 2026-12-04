#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

#include "BibEntry.h"

namespace PaperStudio::Bib {

/** GB/T 7714 等中文格式的细粒度选项（6.1.0）。 */
struct FormatOptions {
    int gbtAuthorLimit = 3;
    bool gbtSpaceBeforeMarker = true;
    QString gbtEtAl = QStringLiteral("等");
    bool gbtWebAccessDate = true;
};

struct CitationStyle {
    QString id;
    QString name;
    QString family;
    QString description;
};

class CitationFormatter {
public:
    static QVector<CitationStyle> styles();
    static QStringList styleIds();
    static QString styleName(const QString& id);
    static QString format(const BibEntry& entry, const QString& styleId, int index = 1,
                          const FormatOptions& options = FormatOptions());
    static QString formatBibliography(const QList<BibEntry>& entries, const QString& styleId,
                                      const FormatOptions& options = FormatOptions());
    static QString sample(const QString& styleId);
    static BibEntry demoEntry();
};

} // namespace PaperStudio::Bib