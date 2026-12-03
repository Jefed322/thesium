#pragma once

#include <QString>
#include <QVector>
#include <QMap>
#include <QSet>

namespace paper {

/** SyncTeX 定位点：源码行 ↔ PDF 页码坐标（pt）。 */
struct SyncPoint {
    int page = 1;       // 1-based PDF 页码
    int line = 1;       // 1-based 源码行
    double x = 0.0;     // PDF x 坐标（pt）
    double y = 0.0;     // PDF y 坐标（pt）
};

/**
 * SyncTeX 索引解析器（S2）。
 * XeTeX/Tectonic 记录：[page,row:line,column
 *   其中 row=源码行号，line=PDF y(scaled pt)，column=PDF x(scaled pt)。
 * scaled point ÷ 65536 = pt。
 */
class SyncTexParser {
public:
    SyncTexParser();

    bool parseFile(const QString& path);
    void parseText(const QString& text);

    /** 正向：源码行 → PDF 位置。 */
    const SyncPoint* forward(int line) const;

    /** 反向：PDF 页码与坐标(pt) → 源码行。 */
    const SyncPoint* backward(int page, double x, double y) const;

    int pointCount() const { return m_points.size(); }
    QVector<SyncPoint> points() const { return m_points; }

private:
    QVector<SyncPoint> m_points;
    QMap<int, QVector<int>> m_byLine;
    QMap<int, QVector<int>> m_byPage;

    void rebuildIndex();
};

} // namespace paper
