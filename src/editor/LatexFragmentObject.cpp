#include "LatexFragmentObject.h"
#include "ui/Theme.h"

#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QTextDocument>
#include <QTextFormat>
#include <algorithm>
#include <numeric>
#include <QSet>
#include <QVector>

namespace paper {

namespace {

QString stripLatex(QString text) {
    text.remove(QRegularExpression(QStringLiteral("(?<!\\\\)%[^\\n]*")));
    text.replace(QStringLiteral("\\%"), QStringLiteral("%"));
    text.replace(QStringLiteral("\\&"), QStringLiteral("&"));
    text.replace(QStringLiteral("\\_"), QStringLiteral("_"));
    text.replace(QStringLiteral("\\#"), QStringLiteral("#"));
    for (int i = 0; i < 4; ++i) {
        text.remove(QRegularExpression(
            QStringLiteral("\\\\[a-zA-Z@]+\\*?(?:\\[[^\\]]*\\])?(?:\\{[^{}]*\\})?")));
    }
    text.replace(QRegularExpression(QStringLiteral("\\\\[a-zA-Z@]+\\*?")), QString());
    text.remove(QRegularExpression(QStringLiteral("\\\\[^a-zA-Z]")));
    text.remove(QLatin1Char('{'));
    text.remove(QLatin1Char('}'));
    text.remove(QLatin1Char('$'));
    text.replace(QStringLiteral("~"), QStringLiteral(" "));
    text.replace(QStringLiteral("--"), QStringLiteral("–"));
    text.replace(QStringLiteral("``"), QStringLiteral("“"));
    text.replace(QStringLiteral("''"), QStringLiteral("”"));
    return text.simplified();
}

QString imageRawPath(const QString& raw) {
    const QRegularExpression re(
        QStringLiteral("\\\\includegraphics\\s*(?:\\[([^\\]]*)\\])?\\s*\\{([^}]*)\\}"));
    const auto match = re.match(raw);
    return match.hasMatch() ? match.captured(2).trimmed() : QString();
}

double imageWidthFactor(const QString& raw) {
    const QRegularExpression re(
        QStringLiteral("width\\s*=\\s*([0-9.]+)\\s*\\\\(?:textwidth|linewidth)"));
    const auto match = re.match(raw);
    if (!match.hasMatch()) return 0.8;
    bool ok = false;
    const double value = match.captured(1).toDouble(&ok);
    if (!ok || value <= 0.0) return 0.8;
    return qBound(0.1, value, 1.0);
}

} // namespace

LatexFragmentObject::LatexFragmentObject(QObject* parent) : QObject(parent) {}

TableGrid LatexFragmentObject::tableFor(const QString& raw) {
    if (m_tables.contains(raw)) return m_tables.value(raw);
    const TableGrid grid = TableAst::parse(raw, 0, raw.size());
    if (m_tables.size() > 64) m_tables.clear();
    m_tables.insert(raw, grid);
    return grid;
}

QImage LatexFragmentObject::imageFor(const QString& path) {
    if (path.isEmpty()) return {};
    if (m_images.contains(path)) return m_images.value(path);
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (m_images.size() > 48) m_images.clear();
    m_images.insert(path, image);
    return image;
}

QString LatexFragmentObject::resolveImage(const QString& raw, const QString& baseDir) {
    const QString key = baseDir + QLatin1Char('|') + raw;
    if (m_paths.contains(key)) return m_paths.value(key);
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return {};

    QStringList candidates;
    if (QDir::isAbsolutePath(trimmed)) {
        candidates << trimmed;
    } else {
        const QDir base(baseDir);
        candidates << base.filePath(trimmed)
                   << base.filePath(QStringLiteral("figures/") + trimmed)
                   << base.filePath(QStringLiteral("images/") + trimmed);
    }
    static const QStringList suffixes = {
        QString(), QStringLiteral(".png"), QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
        QStringLiteral(".pdf"), QStringLiteral(".eps"), QStringLiteral(".svg")};
    for (const QString& candidate : candidates) {
        for (const QString& suffix : suffixes) {
            const QString path = candidate + suffix;
            if (QFileInfo::exists(path)) {
                const QString absolute = QFileInfo(path).absoluteFilePath();
                if (m_paths.size() > 128) m_paths.clear();
                m_paths.insert(key, absolute);
                return absolute;
            }
        }
    }
    m_paths.insert(key, QString());
    return {};
}

QSizeF LatexFragmentObject::imageSize(const QString& raw, const QString& baseDir,
                                      double maxWidth) {
    const QString path = resolveImage(imageRawPath(raw), baseDir);
    const double factor = imageWidthFactor(raw);
    const QImage image = imageFor(path);
    if (image.isNull()) {
        return QSizeF(qBound(180.0, maxWidth * factor, maxWidth), 92.0);
    }
    const double width = qBound(120.0, maxWidth * factor, maxWidth);
    const double height = width * image.height() / qMax(1, image.width());
    return QSizeF(width, qMin(height, 520.0));
}

QSizeF LatexFragmentObject::intrinsicSize(QTextDocument* doc, int posInDocument,
                                          const QTextFormat& format) {
    Q_UNUSED(posInDocument);
    const QString raw = format.property(PropSource).toString();
    const QString kind = format.property(PropKind).toString();
    const QString baseDir = format.property(PropBaseDir).toString();
    const QString displayProp = format.property(PropDisplay).toString();
    const double docWidth = qBound(280.0,
                                   doc->textWidth() > 0 ? doc->textWidth() - 18.0
                                                        : doc->pageSize().width() - 18.0,
                                   760.0);

    if (kind == QStringLiteral("table")) {
        const TableGrid grid = tableFor(raw);
        const int rows = qMax(1, grid.rows);
        const int cols = qMax(1, grid.cols);
        const double header = 32.0;
        const double body = 27.0;
        return QSizeF(docWidth, rows * body + header + 8.0);
    }
    if (kind == QStringLiteral("image")) {
        return imageSize(raw, baseDir, docWidth);
    }

    const QFont font = doc->defaultFont();
    const QFontMetricsF fm(font);
    const QString display = !displayProp.isEmpty()
                                ? displayProp
                                : (raw.isEmpty() ? QStringLiteral("⟨fragment⟩") : raw);
    const bool plainText = kind == QStringLiteral("citation") || kind == QStringLiteral("inline-text");
    const double pad = plainText ? 2.0 : 12.0;
    return QSizeF(fm.horizontalAdvance(display) + pad, fm.height() + (plainText ? 0.0 : 6.0));
}

void LatexFragmentObject::drawTable(QPainter* painter, const QRectF& rect,
                                    const TableGrid& grid, const QFont& baseFont) {
    const int rows = qMax(1, grid.rows);
    const int cols = qMax(1, grid.cols);
    QFont font = baseFont;
    font.setPointSizeF(9.0);
    font.setFamilies(theme::UiFonts);
    painter->setFont(font);
    const QFontMetricsF fm(font);
    const double headerHeight = 32.0;
    const double rowHeight = 27.0;

    QVector<QVector<const TableCell*>> cells(rows, QVector<const TableCell*>(cols, nullptr));
    for (const TableCell& cell : grid.cells) {
        if (cell.row < 0 || cell.row >= rows || cell.col < 0 || cell.col >= cols) continue;
        if (!cells[cell.row][cell.col]) cells[cell.row][cell.col] = &cell;
    }

    QVector<double> widths(cols, 52.0);
    for (int c = 0; c < cols; ++c) {
        double maxWidth = 44.0;
        for (int r = 0; r < rows; ++r) {
            const TableCell* cell = cells[r][c];
            if (!cell || cell->colSpan > 1) continue;
            maxWidth = qMax(maxWidth, fm.horizontalAdvance(stripLatex(cell->raw)) + 16.0);
        }
        widths[c] = maxWidth;
    }
    const double total = std::accumulate(widths.begin(), widths.end(), 0.0);
    const double available = qMax(120.0, rect.width());
    if (total > available) {
        for (double& width : widths) width *= available / total;
    } else {
        const double extra = (available - total) / cols;
        for (double& width : widths) width += extra;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setClipRect(rect);
    painter->fillRect(rect, QColor(QStringLiteral("#FFFFFF")));

    double y = rect.top() + 4.0;
    QVector<double> rowTops(rows + 1, y);
    for (int r = 0; r < rows; ++r) {
        const double height = (r == 0) ? headerHeight : rowHeight;
        rowTops[r] = y;
        y += height;
    }
    rowTops[rows] = y;

    QVector<double> colLefts(cols + 1, rect.left());
    double x = rect.left();
    for (int c = 0; c < cols; ++c) {
        colLefts[c] = x;
        x += widths[c];
    }
    colLefts[cols] = x;

    QSet<QString> covered;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            if (covered.contains(QStringLiteral("%1:%2").arg(r).arg(c))) continue;
            const TableCell* cell = cells[r][c];
            const int rowSpan = cell ? qBound(1, cell->rowSpan, rows - r) : 1;
            const int colSpan = cell ? qBound(1, cell->colSpan, cols - c) : 1;
            const QRectF cellRect(QPointF(colLefts[c], rowTops[r]),
                                  QPointF(colLefts[qMin(cols, c + colSpan)],
                                          rowTops[qMin(rows, r + rowSpan)]));
            for (int rr = r; rr < r + rowSpan; ++rr) {
                for (int cc = c; cc < c + colSpan; ++cc) {
                    if (rr != r || cc != c) {
                        covered.insert(QStringLiteral("%1:%2").arg(rr).arg(cc));
                    }
                }
            }

            if (r == 0) painter->fillRect(cellRect, QColor(QStringLiteral("#F1F5F9")));
            else if (r % 2 == 0) painter->fillRect(cellRect, QColor(QStringLiteral("#F8FAFC")));

            painter->setPen(QPen(QColor(QStringLiteral("#CBD5E1")), 1.0));
            painter->drawRect(cellRect.adjusted(0.5, 0.5, -0.5, -0.5));
            if (cell) {
                QFont cellFont = font;
                if (r == 0) cellFont.setBold(true);
                painter->setFont(cellFont);
                painter->setPen(QColor(r == 0 ? QStringLiteral("#0F172A")
                                              : QStringLiteral("#1E293B")));
                const QString text = stripLatex(cell->raw);
                const double pad = 7.5;
                const QRectF textRect = cellRect.adjusted(pad, 2, -pad, -2);
                const QString elided = fm.elidedText(text, Qt::ElideRight,
                                                     qMax(8, int(textRect.width())));
                painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
            }
        }
    }
    painter->setPen(QPen(QColor(QStringLiteral("#94A3B8")), 1.2));
    painter->drawRect(QRectF(colLefts[0], rowTops[0], colLefts[cols] - colLefts[0],
                             rowTops[rows] - rowTops[0]));
    painter->restore();
}

void LatexFragmentObject::drawImage(QPainter* painter, const QRectF& rect,
                                    const QString& raw, const QString& baseDir) {
    const QString path = resolveImage(imageRawPath(raw), baseDir);
    const QImage image = imageFor(path);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->setClipRect(rect);

    if (image.isNull()) {
        painter->setPen(QPen(QColor(QStringLiteral("#94A3B8")), 1.2, Qt::DashLine));
        painter->setBrush(QColor(QStringLiteral("#F8FAFC")));
        painter->drawRoundedRect(rect.adjusted(1, 1, -1, -1), 6, 6);
        painter->setPen(QColor(QStringLiteral("#64748B")));
        QFont font = painter->font();
        font.setPointSizeF(9.0);
        painter->setFont(font);
        painter->drawText(rect.adjusted(10, 6, -10, -6), Qt::AlignCenter,
                          QStringLiteral("图片未找到\n%1")
                              .arg(QFileInfo(imageRawPath(raw)).fileName()));
        painter->restore();
        return;
    }

    const QSizeF target = imageSize(raw, baseDir, rect.width());
    const QRectF drawRect(rect.left() + (rect.width() - target.width()) / 2.0,
                          rect.top(), target.width(), target.height());
    painter->fillRect(drawRect, QColor(QStringLiteral("#FFFFFF")));
    painter->setPen(QPen(QColor(QStringLiteral("#CBD5E1")), 1.0));
    painter->drawRect(drawRect.adjusted(0.5, 0.5, -0.5, -0.5));
    painter->drawImage(drawRect.adjusted(1, 1, -1, -1),
                       image.scaled(drawRect.size().toSize(), Qt::KeepAspectRatio,
                                    Qt::SmoothTransformation));
    painter->restore();
}

void LatexFragmentObject::drawObject(QPainter* painter, const QRectF& rect,
                                     QTextDocument* doc, int posInDocument,
                                     const QTextFormat& format) {
    Q_UNUSED(posInDocument);
    const QString raw = format.property(PropSource).toString();
    const QString kind = format.property(PropKind).toString();
    const QString baseDir = format.property(PropBaseDir).toString();
    const QString displayProp = format.property(PropDisplay).toString();
    const bool plainText = kind == QStringLiteral("citation") || kind == QStringLiteral("inline-text");

    if (kind == QStringLiteral("table")) {
        drawTable(painter, rect, tableFor(raw), doc->defaultFont());
        return;
    }
    if (kind == QStringLiteral("image")) {
        drawImage(painter, rect, raw, baseDir);
        return;
    }

    // 语义芯片：opaque 浅黄（不可直接编辑的源码片段），引用/占位浅蓝。
    // 引用与已知文本命令以接近 PDF 的纯文本呈现，不再套黄色源码芯片。
    QColor bg = (kind == QStringLiteral("opaque"))
                    ? QColor(theme::tokenColor("opaqueBg")) : QColor(theme::tokenColor("accentSoft"));
    QColor fg = (kind == QStringLiteral("opaque"))
                    ? QColor(theme::tokenColor("opaqueFg")) : QColor(theme::tokenColor("accentText"));
    if (plainText) fg = QColor(theme::tokenColor("textPrimary"));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    if (!plainText) {
        painter->setPen(QPen(bg.darker(120), 1));
        painter->setBrush(bg);
        painter->drawRoundedRect(rect.adjusted(1, 1, -1, -1), 4, 4);
    }

    painter->setPen(fg);
    QFont font = doc->defaultFont();
    font.setPointSizeF(font.pointSizeF() * 0.92);
    painter->setFont(font);
    const QString display = !displayProp.isEmpty()
                                ? displayProp
                                : (raw.isEmpty() ? QStringLiteral("⟨fragment⟩") : raw);
    painter->drawText(rect, Qt::AlignCenter, display);
    painter->restore();
}

} // namespace paper