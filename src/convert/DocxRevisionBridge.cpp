#include "DocxRevisionBridge.h"

#include <QDateTime>
#include <QHash>
#include <QXmlStreamReader>

namespace paper {
namespace convert {

QString DocxRevisionBridge::toWml(const Revision& revision) {
    const QString id = revision.id.isEmpty()
        ? QStringLiteral("1") : QString::number(qHash(revision.id));
    const QString author = revision.author.toHtmlEscaped();
    const QString date = QDateTime::fromMSecsSinceEpoch(revision.timestamp)
        .toString(Qt::ISODate);
    if (!revision.deleted.isEmpty()) {
        return QStringLiteral("<w:del w:id=\"%1\" w:author=\"%2\" w:date=\"%3\">"
                              "<w:r><w:delText>%4</w:delText></w:r></w:del>")
            .arg(id, author, date, revision.deleted.toHtmlEscaped());
    }
    return QStringLiteral("<w:ins w:id=\"%1\" w:author=\"%2\" w:date=\"%3\">"
                          "<w:r><w:t xml:space=\"preserve\">%4</w:t></w:r></w:ins>")
        .arg(id, author, date, revision.inserted.toHtmlEscaped());
}

QString DocxRevisionBridge::toWml(const QVector<Revision>& revisions) {
    QString out;
    for (const Revision& revision : revisions) {
        if (revision.state != RevisionState::Open) continue;
        out += toWml(revision);
    }
    return out;
}

QVector<DocxRevisionRecord> DocxRevisionBridge::parseWml(const QString& xml) {
    QVector<DocxRevisionRecord> records;
    QXmlStreamReader reader(xml);
    reader.setNamespaceProcessing(false);
    auto localName = [&reader]() {
        const QString qualified = reader.qualifiedName().toString();
        const int colon = qualified.lastIndexOf(QChar(':'));
        return colon >= 0 ? qualified.mid(colon + 1) : qualified;
    };
    DocxRevisionRecord current;
    bool inRevision = false;
    QString revisionTag;

    auto closeCurrent = [&]() {
        if (!inRevision) return;
        if (!current.text.isEmpty()) records.append(current);
        current = DocxRevisionRecord();
        inRevision = false;
        revisionTag.clear();
    };

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const QString name = localName();
            const bool isIns = name.compare(QStringLiteral("ins"), Qt::CaseInsensitive) == 0;
            const bool isDel = name.compare(QStringLiteral("del"), Qt::CaseInsensitive) == 0;
            if (isIns || isDel) {
                closeCurrent();
                inRevision = true;
                revisionTag = name;
                current.type = isIns ? QStringLiteral("insert")
                                     : QStringLiteral("delete");
                current.id = reader.attributes().value(QStringLiteral("id")).toString();
                current.author = reader.attributes().value(QStringLiteral("author")).toString();
                current.date = reader.attributes().value(QStringLiteral("date")).toString();
            } else if (inRevision && (name.compare(QStringLiteral("t"), Qt::CaseInsensitive) == 0
                                      || name.compare(QStringLiteral("delText"), Qt::CaseInsensitive) == 0)) {
                current.text += reader.readElementText();
            }
        } else if (reader.isEndElement() && inRevision
                   && localName().compare(revisionTag,
                                          Qt::CaseInsensitive) == 0) {
            closeCurrent();
        }
    }
    closeCurrent();
    return records;
}

QVector<Revision> DocxRevisionBridge::toRevisions(
    const QVector<DocxRevisionRecord>& records) {
    QVector<Revision> result;
    for (const DocxRevisionRecord& record : records) {
        Revision revision;
        revision.id = record.id.isEmpty()
            ? QStringLiteral("docx-%1").arg(result.size() + 1)
            : record.id;
        revision.author = record.author;
        revision.timestamp = QDateTime::fromString(record.date, Qt::ISODate)
            .toMSecsSinceEpoch();
        revision.state = RevisionState::Open;
        revision.anchorId = QStringLiteral("docx");
        revision.contextHash = record.type;
        if (record.type == QStringLiteral("delete")) {
            revision.deleted = record.text;
        } else {
            revision.inserted = record.text;
        }
        result.append(revision);
    }
    return result;
}

} // namespace convert
} // namespace paper
