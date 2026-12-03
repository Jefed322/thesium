#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

enum class DiffLineType {
    Context,  // 未变化
    Added,    // 仅新文本有
    Removed,  // 仅旧文本有
};

struct DiffLine {
    DiffLineType type = DiffLineType::Context;
    QString text;
    int oldLine = 0;  // 1-based；无对应行时为 0
    int newLine = 0;
};

struct DiffStats {
    int added = 0;
    int removed = 0;
    int context = 0;
};

/**
 * 逐行文本差异（LCS）。用于版本历史对比。
 * 超过保护阈值时退化为整体替换，避免超大文档导致 O(n*m) 内存爆炸。
 */
class TextDiff {
public:
    static QVector<DiffLine> diff(const QString& oldText, const QString& newText);
    static DiffStats stats(const QVector<DiffLine>& lines);

    /** 渲染为带底色的 HTML，用于 QTextBrowser。 */
    static QString toHtml(const QVector<DiffLine>& lines);

    /** 行数上限，超出后使用整体替换策略。 */
    static constexpr int kMaxLcsLines = 2000;

private:
    static QStringList splitLines(const QString& text);
    static QVector<DiffLine> fallbackDiff(const QStringList& oldLines,
                                          const QStringList& newLines);
};

} // namespace paper
