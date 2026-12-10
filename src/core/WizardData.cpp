#include "WizardData.h"

#include <QChar>

namespace paper {

int WizardTable::columnCount() const {
    int max = 0;
    for (const QStringList& row : rows) max = qMax(max, row.size());
    return max;
}

int WizardTable::rowCount() const { return rows.size(); }

bool WizardTable::isEmpty() const { return rows.isEmpty(); }

namespace WizardData {

QString escape(const QString& text) {
    QString out;
    out.reserve(text.size() + 8);
    for (QChar ch : text) {
        switch (ch.unicode()) {
            case '\\': out += QStringLiteral("\\textbackslash{}"); break;
            case '&':  out += QStringLiteral("\\&"); break;
            case '%':  out += QStringLiteral("\\%"); break;
            case '#':  out += QStringLiteral("\\#"); break;
            case '_':  out += QStringLiteral("\\_"); break;
            case '$':  out += QStringLiteral("\\$"); break;
            case '{':  out += QStringLiteral("\\{"); break;
            case '}':  out += QStringLiteral("\\}"); break;
            case '~':  out += QStringLiteral("\\textasciitilde{}"); break;
            case '^':  out += QStringLiteral("\\textasciicircum{}"); break;
            default:   out += ch; break;
        }
    }
    return out;
}

QChar alignChar(WizardAlign align) {
    switch (align) {
        case WizardAlign::Left:   return QLatin1Char('l');
        case WizardAlign::Right:  return QLatin1Char('r');
        case WizardAlign::Center:
        default:                  return QLatin1Char('c');
    }
}

QString table(const WizardTable& data, const QString& caption, const QString& label,
              WizardAlign align, bool booktabs, bool scaleToWidth) {
    if (data.isEmpty()) return QString();

    const int cols = qMax(1, data.columnCount());
    const QString colSpec(cols, alignChar(align));

    QString body;
    const int startRow = data.firstRowIsHeader && data.rows.size() > 1 ? 1 : 0;
    for (int r = 0; r < data.rows.size(); ++r) {
        if (r < startRow) continue;
        const QStringList& row = data.rows.at(r);
        QString line;
        for (int c = 0; c < cols; ++c) {
            if (c > 0) line += QStringLiteral(" & ");
            line += escape(c < row.size() ? row.at(c) : QString());
        }
        line += QStringLiteral(" \\\\\n");
        body += line;
    }

    const QString cap = caption.trimmed().isEmpty() ? QStringLiteral("表格标题") : caption.trimmed();
    QString out = QStringLiteral("\\begin{table}[htbp]\n  \\centering\n  \\caption{%1}\n");
    out = out.arg(escape(cap));
    if (!label.trimmed().isEmpty())
        out += QStringLiteral("  \\label{%1}\n").arg(label.trimmed());
    out += QStringLiteral("  \\begin{tabular}{%1}\n").arg(colSpec);
    if (booktabs) out += QStringLiteral("    \\toprule\n");
    else out += QStringLiteral("    \\hline\n");

    if (data.firstRowIsHeader && data.rows.size() > 0) {
        QString header;
        const QStringList& h = data.rows.first();
        for (int c = 0; c < cols; ++c) {
            if (c > 0) header += QStringLiteral(" & ");
            header += escape(c < h.size() ? h.at(c) : QString());
        }
        out += QStringLiteral("    %1 \\\\\n").arg(header);
        if (booktabs) out += QStringLiteral("    \\midrule\n");
        else out += QStringLiteral("    \\hline\n");
    }

    out += body;
    if (booktabs) out += QStringLiteral("    \\bottomrule\n");
    else out += QStringLiteral("    \\hline\n");
    out += QStringLiteral("  \\end{tabular}\n\\end{table}");
    if (scaleToWidth)
        out.prepend(QStringLiteral("\\resizebox{\\linewidth}{!}{%\n"));
    if (scaleToWidth)
        out.append(QStringLiteral("\n}"));
    return out;
}

QString image(const QString& relativePath, const QString& width, const QString& caption,
              const QString& label, bool centered, bool floatPosition, bool scaleToLineWidth) {
    QString path = relativePath.trimmed();
    if (path.isEmpty()) path = QStringLiteral("figure.png");
    const QString w = scaleToLineWidth || width.trimmed().isEmpty()
        ? QStringLiteral("0.8\\linewidth") : width.trimmed();
    const QString cap = caption.trimmed().isEmpty() ? QStringLiteral("图片标题") : caption.trimmed();

    QString out = floatPosition ? QStringLiteral("\\begin{figure}[htbp]\n")
                                : QStringLiteral("\\begin{figure}[H]\n");
    if (centered) out += QStringLiteral("  \\centering\n");
    out += QStringLiteral("  \\includegraphics[width=%1]{%2}\n").arg(w, path);
    out += QStringLiteral("  \\caption{%1}\n").arg(escape(cap));
    if (!label.trimmed().isEmpty())
        out += QStringLiteral("  \\label{%1}\n").arg(label.trimmed());
    out += QStringLiteral("\\end{figure}");
    return out;
}

QString formula(const QString& latex, WizardFormulaEnv env) {
    const QString body = latex.trimmed();
    if (body.isEmpty()) return QString();
    switch (env) {
        case WizardFormulaEnv::Inline:
            return QStringLiteral("$%1$").arg(body);
        case WizardFormulaEnv::Align:
            return QStringLiteral("\\begin{align}\n%1\n\\end{align}").arg(body);
        case WizardFormulaEnv::Equation:
        default:
            return QStringLiteral("\\begin{equation}\n%1\n\\end{equation}").arg(body);
    }
}

QString citation(const QStringList& keys) {
    QStringList cleaned;
    for (const QString& k : keys) {
        const QString key = k.trimmed();
        if (!key.isEmpty() && !cleaned.contains(key)) cleaned.append(key);
    }
    if (cleaned.isEmpty()) return QStringLiteral("\\cite{key}");
    return QStringLiteral("\\cite{%1}").arg(cleaned.join(QLatin1Char(',')));
}

WizardTable parseDelimited(const QString& text, QChar separator) {
    WizardTable result;
    QStringList row;
    QString cell;
    bool inQuotes = false;

    auto flushCell = [&]() {
        row.append(cell);
        cell.clear();
    };
    auto flushRow = [&]() {
        flushCell();
        if (!(row.size() == 1 && row.first().trimmed().isEmpty())) result.rows.append(row);
        row.clear();
    };

    for (int i = 0; i < text.size(); ++i) {
        const QChar ch = text.at(i);
        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('"')) {
                    cell += QLatin1Char('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cell += ch;
            }
            continue;
        }
        if (ch == QLatin1Char('"')) {
            inQuotes = true;
        } else if (ch == separator) {
            flushCell();
        } else if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            if (ch == QLatin1Char('\r') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('\n')) ++i;
            flushRow();
        } else {
            cell += ch;
        }
    }
    flushRow();
    return result;
}

WizardTable makeTable(const QVector<QStringList>& rows, bool firstRowIsHeader) {
    WizardTable out;
    out.rows = rows;
    out.firstRowIsHeader = firstRowIsHeader && rows.size() > 1;
    int max = out.columnCount();
    for (QStringList& row : out.rows) {
        while (row.size() < max) row.append(QString());
    }
    return out;
}

} // namespace WizardData
} // namespace paper
