#include "ReferenceExporter.h"

#include "BibParser.h"

#include <QStringList>

namespace PaperStudio::Bib {

QString ReferenceExporter::formatName(Format format) {
    switch (format) {
    case Format::Bib: return QStringLiteral("BibTeX (.bib)");
    case Format::Ris: return QStringLiteral("RIS (.ris)");
    case Format::Enw: return QStringLiteral("EndNote (.enw)");
    }
    return QString();
}

QString ReferenceExporter::fileSuffix(Format format) {
    switch (format) {
    case Format::Bib: return QStringLiteral("bib");
    case Format::Ris: return QStringLiteral("ris");
    case Format::Enw: return QStringLiteral("enw");
    }
    return QStringLiteral("txt");
}

QString ReferenceExporter::exportText(const QList<BibEntry>& entries, Format format) {
    switch (format) {
    case Format::Bib: return writeBibSelection(entries);
    case Format::Ris: return writeRis(entries);
    case Format::Enw: return writeEnw(entries);
    }
    return QString();
}

QString ReferenceExporter::writeBibSelection(const QList<BibEntry>& entries) {
    return writeBib(entries);
}

QString ReferenceExporter::writeRis(const QList<BibEntry>& entries) {
    QStringList out;
    for (const BibEntry& e : entries) {
        const QString type = e.type.toLower();
        QString ty = QStringLiteral("GEN");
        if (type == QStringLiteral("article")) ty = QStringLiteral("JOUR");
        else if (type == QStringLiteral("book")) ty = QStringLiteral("BOOK");
        else if (type == QStringLiteral("incollection")) ty = QStringLiteral("CHAP");
        else if (type == QStringLiteral("inproceedings")) ty = QStringLiteral("CONF");
        else if (type == QStringLiteral("thesis") || type == QStringLiteral("phdthesis")) ty = QStringLiteral("THES");
        else if (type == QStringLiteral("techreport")) ty = QStringLiteral("RPRT");
        out << QStringLiteral("TY  - %1").arg(ty);
        const QStringList authors = e.authors();
        for (const QString& a : authors) out << QStringLiteral("AU  - %1").arg(a);
        auto emitField = [&out, &e](const QString& tag, const QString& field) {
            const QString v = e.get(field);
            if (!v.isEmpty()) out << QStringLiteral("%1  - %2").arg(tag, v);
        };
        emitField(QStringLiteral("TI"), QStringLiteral("title"));
        emitField(QStringLiteral("T2"), QStringLiteral("booktitle"));
        emitField(QStringLiteral("JO"), QStringLiteral("journal"));
        emitField(QStringLiteral("PY"), QStringLiteral("year"));
        emitField(QStringLiteral("VL"), QStringLiteral("volume"));
        emitField(QStringLiteral("IS"), QStringLiteral("number"));
        emitField(QStringLiteral("SP"), QStringLiteral("pages"));
        emitField(QStringLiteral("DO"), QStringLiteral("doi"));
        emitField(QStringLiteral("UR"), QStringLiteral("url"));
        emitField(QStringLiteral("AB"), QStringLiteral("abstract"));
        for (const QString& kw : e.get(QStringLiteral("keywords")).split(',')) {
            if (!kw.trimmed().isEmpty()) out << QStringLiteral("KW  - %1").arg(kw.trimmed());
        }
        out << QStringLiteral("ER  - ");
        out << QString();
    }
    return out.join('\n');
}

QString ReferenceExporter::writeEnw(const QList<BibEntry>& entries) {
    QStringList out;
    for (const BibEntry& e : entries) {
        auto emitField = [&out, &e](const QString& code, const QString& field) {
            const QString v = e.get(field);
            if (!v.isEmpty()) out << QStringLiteral("%%%1 %2").arg(code, v);
        };
        emitField(QStringLiteral("T"), QStringLiteral("title"));
        for (const QString& a : e.authors()) {
            out << QStringLiteral("%A %1").arg(a);
        }
        emitField(QStringLiteral("J"), QStringLiteral("journal"));
        emitField(QStringLiteral("B"), QStringLiteral("booktitle"));
        emitField(QStringLiteral("Y"), QStringLiteral("year"));
        emitField(QStringLiteral("V"), QStringLiteral("volume"));
        emitField(QStringLiteral("N"), QStringLiteral("number"));
        emitField(QStringLiteral("P"), QStringLiteral("pages"));
        emitField(QStringLiteral("X"), QStringLiteral("abstract"));
        emitField(QStringLiteral("U"), QStringLiteral("url"));
        emitField(QStringLiteral("8"), QStringLiteral("doi"));
        for (const QString& kw : e.get(QStringLiteral("keywords")).split(',')) {
            if (!kw.trimmed().isEmpty()) out << QStringLiteral("%K %1").arg(kw.trimmed());
        }
        out << QString();
    }
    return out.join('\n');
}

} // namespace PaperStudio::Bib
