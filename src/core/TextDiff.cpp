#include "TextDiff.h"

#include <QtAlgorithms>

namespace paper {

namespace {

struct Op {
    char kind;  // '=' / '+' / '-'
    int oldIdx; // 0-based index into oldLines, -1 when absent
    int newIdx; // 0-based index into newLines, -1 when absent
};

// 把 QString 按行拆分；保留末尾空行以便 diff 还原完全一致。
QStringList splitText(const QString& text) {
    QStringList lines = text.split(QLatin1Char('\n'));
    return lines;
}

} // namespace

QStringList TextDiff::splitLines(const QString& text) {
    return splitText(text);
}

QVector<DiffLine> TextDiff::fallbackDiff(const QStringList& oldLines,
                                         const QStringList& newLines) {
    QVector<DiffLine> result;
    result.reserve(oldLines.size() + newLines.size());
    for (int i = 0; i < oldLines.size(); ++i) {
        result.append({DiffLineType::Removed, oldLines.at(i), i + 1, 0});
    }
    for (int i = 0; i < newLines.size(); ++i) {
        result.append({DiffLineType::Added, newLines.at(i), 0, i + 1});
    }
    return result;
}

QVector<DiffLine> TextDiff::diff(const QString& oldText, const QString& newText) {
    const QStringList oldLines = splitText(oldText);
    const QStringList newLines = splitText(newText);
    const int n = oldLines.size();
    const int m = newLines.size();

    if (n > kMaxLcsLines || m > kMaxLcsLines) {
        return fallbackDiff(oldLines, newLines);
    }

    // dp[i][j] = LCS length of oldLines[0..i) and newLines[0..j)
    QVector<QVector<int>> dp(n + 1, QVector<int>(m + 1, 0));
    for (int i = 1; i <= n; ++i) {
        for (int j = 1; j <= m; ++j) {
            if (oldLines.at(i - 1) == newLines.at(j - 1)) {
                dp[i][j] = dp[i - 1][j - 1] + 1;
            } else {
                dp[i][j] = qMax(dp[i - 1][j], dp[i][j - 1]);
            }
        }
    }

    QVector<Op> ops;
    ops.reserve(n + m);
    int i = n;
    int j = m;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && oldLines.at(i - 1) == newLines.at(j - 1)) {
            ops.append({'=', i - 1, j - 1});
            --i;
            --j;
        } else if (j > 0 && (i == 0 || dp[i][j - 1] >= dp[i - 1][j])) {
            ops.append({'+', -1, j - 1});
            --j;
        } else {
            ops.append({'-', i - 1, -1});
            --i;
        }
    }
    std::reverse(ops.begin(), ops.end());

    QVector<DiffLine> result;
    result.reserve(ops.size());
    for (const Op& op : ops) {
        switch (op.kind) {
        case '=':
            result.append({DiffLineType::Context, oldLines.at(op.oldIdx),
                           op.oldIdx + 1, op.newIdx + 1});
            break;
        case '+':
            result.append({DiffLineType::Added, newLines.at(op.newIdx), 0,
                           op.newIdx + 1});
            break;
        case '-':
            result.append({DiffLineType::Removed, oldLines.at(op.oldIdx),
                           op.oldIdx + 1, 0});
            break;
        default:
            break;
        }
    }
    return result;
}

DiffStats TextDiff::stats(const QVector<DiffLine>& lines) {
    DiffStats s;
    for (const DiffLine& line : lines) {
        switch (line.type) {
        case DiffLineType::Added: ++s.added; break;
        case DiffLineType::Removed: ++s.removed; break;
        case DiffLineType::Context: ++s.context; break;
        }
    }
    return s;
}

QString TextDiff::toHtml(const QVector<DiffLine>& lines) {
    QString html = QStringLiteral(
        "<div style='font-family:Consolas,Monospace;font-size:12px;white-space:pre;'>");
    for (const DiffLine& line : lines) {
        QString bg;
        QString sign;
        QString color;
        switch (line.type) {
        case DiffLineType::Added:
            bg = QStringLiteral("#e6ffed");
            sign = QStringLiteral("+");
            color = QStringLiteral("#22863a");
            break;
        case DiffLineType::Removed:
            bg = QStringLiteral("#ffeef0");
            sign = QStringLiteral("-");
            color = QStringLiteral("#b31d28");
            break;
        case DiffLineType::Context:
            bg = QStringLiteral("transparent");
            sign = QStringLiteral(" ");
            color = QStringLiteral("#333333");
            break;
        }
        const QString escaped = line.text.toHtmlEscaped();
        html += QStringLiteral(
                    "<div style='background:%1;color:%2;'>%3 %4</div>")
                    .arg(bg, color, sign, escaped);
    }
    html += QStringLiteral("</div>");
    return html;
}

} // namespace paper
