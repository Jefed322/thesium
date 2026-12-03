#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "BibEntry.h"

namespace PaperStudio::Bib {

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
    static QString format(const BibEntry& entry, const QString& styleId, int index = 1);
    static QString sample(const QString& styleId);
    static BibEntry demoEntry();
};

} // namespace PaperStudio::Bib