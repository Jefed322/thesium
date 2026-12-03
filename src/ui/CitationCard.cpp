#include "CitationCard.h"

namespace paper {

QString citationCardHtml(const QStringList& keys,
                         const PaperStudio::Bib::LocalLibrary& library) {
    QString html = QStringLiteral(
        "<div style='font-family:\"Segoe UI\";font-size:12px;max-width:420px;'>");
    html += QStringLiteral("<p style='margin:0 0 4px 0;color:#0f766e;font-weight:600;'>")
            + QStringLiteral("引用 %1 条").arg(keys.size())
            + QStringLiteral("</p>");

    for (const QString& key : keys) {
        html += QStringLiteral(
            "<div style='border-top:1px solid #e2e8f0;padding-top:4px;margin-top:4px;'>");
        const PaperStudio::Bib::BibEntry* entry = library.get(key);
        if (!entry) {
            html += QStringLiteral("<b style='color:#b91c1c;'>")
                    + key.toHtmlEscaped()
                    + QStringLiteral("</b> <span style='color:#b91c1c;'>· 未在本地库找到</span>");
        } else {
            const QStringList authors = entry->authors();
            const QString authorText = authors.isEmpty()
                                           ? QStringLiteral("佚名")
                                           : authors.join(QStringLiteral(", "));
            const QString venue = entry->get(
                entry->type == QStringLiteral("article") ? QStringLiteral("journal")
                                                         : QStringLiteral("booktitle"));
            html += QStringLiteral("<b style='color:#1e293b;'>")
                    + entry->title().toHtmlEscaped() + QStringLiteral("</b><br/>");
            html += QStringLiteral("<span style='color:#475569;'>")
                    + authorText.toHtmlEscaped()
                    + (entry->year().isEmpty() ? QString()
                                               : QStringLiteral(" · ") + entry->year().toHtmlEscaped())
                    + QStringLiteral("</span><br/>");
            QString meta = venue.toHtmlEscaped();
            if (!meta.isEmpty()) meta += QStringLiteral(" · ");
            meta += key.toHtmlEscaped();
            const QString doi = entry->doi();
            if (!doi.isEmpty()) meta += QStringLiteral(" · DOI: ") + doi.toHtmlEscaped();
            html += QStringLiteral("<span style='color:#64748b;'>") + meta + QStringLiteral("</span>");
        }
        html += QStringLiteral("</div>");
    }
    html += QStringLiteral("</div>");
    return html;
}

} // namespace paper
