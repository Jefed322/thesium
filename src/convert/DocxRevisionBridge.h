#pragma once

#include "RevisionLayer.h"

#include <QString>
#include <QVector>

namespace paper {
namespace convert {

/** Word 修订标记与旁车 RevisionLayer 的桥接数据。 */
struct DocxRevisionRecord {
    QString id;
    QString author;
    QString date;
    QString type = QStringLiteral("insert");  // insert | delete
    QString text;
};

/**
 * Word WML 修订桥接。
 *
 * canonical .tex 永远不写修订宏；本类只负责生成/解析 `w:ins` / `w:del`
 * 片段，供 docx 导入导出管线在多进程转换前后交换修订语义。
 */
class DocxRevisionBridge {
public:
    static QString toWml(const Revision& revision);
    static QString toWml(const QVector<Revision>& revisions);

    static QVector<DocxRevisionRecord> parseWml(const QString& xml);
    static QVector<Revision> toRevisions(
        const QVector<DocxRevisionRecord>& records);
};

} // namespace convert
} // namespace paper
