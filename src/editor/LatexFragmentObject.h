#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QTextObjectInterface>

#include "TableAst.h"

namespace paper {

/**
 * 自定义文本对象：在可视化视图中渲染表格、图片、opaque LaTeX 片段与引用占位。
 * 表格/图片仍只占 1 个对象字符，源码映射不变；绘制由 Qt 原生文本布局完成。
 */
class LatexFragmentObject : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    enum { ObjectType = QTextFormat::UserObject + 1 };
    enum {
        PropSource = 1,   // 原始 LaTeX 片段
        PropKind = 2,     // table | image | opaque | placeholder
        PropNodeId = 3,
        PropBaseDir = 4,  // 图片相对路径的基准目录
        PropDisplay = 5   // 呈现文本（引用为 [1] / (作者, 年份)，命令为 TeX 等）
    };

    explicit LatexFragmentObject(QObject* parent = nullptr);

    QSizeF intrinsicSize(QTextDocument* doc, int posInDocument,
                         const QTextFormat& format) override;
    void drawObject(QPainter* painter, const QRectF& rect, QTextDocument* doc,
                    int posInDocument, const QTextFormat& format) override;

private:
    TableGrid tableFor(const QString& raw);
    QImage imageFor(const QString& path);
    QString resolveImage(const QString& raw, const QString& baseDir);
    QSizeF imageSize(const QString& raw, const QString& baseDir, double maxWidth);
    void drawTable(QPainter* painter, const QRectF& rect, const TableGrid& grid,
                   const QFont& baseFont);
    void drawImage(QPainter* painter, const QRectF& rect, const QString& raw,
                   const QString& baseDir);

    QHash<QString, TableGrid> m_tables;
    QHash<QString, QImage> m_images;
    QHash<QString, QString> m_paths;
};

} // namespace paper