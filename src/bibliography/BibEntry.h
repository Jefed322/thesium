#pragma once

#include <QString>
#include <QStringList>
#include <QMap>
#include <QJsonObject>

namespace PaperStudio::Bib {

/** 文本归一化：去花括号、压缩空白、小写。 */
QString normalizeText(const QString& value);
/** 标题指纹（去标点 + 可选年份）。 */
QString titleFingerprint(const QString& title, const QString& year = {});
/** DOI 归一化：去 http(s)://doi.org/ 前缀、小写、去空白。 */
QString doiNormalized(const QString& doi);

/** 一条文献。fields 保存原始 BibTeX 字段；扩展元数据存旁车文件。 */
struct BibEntry {
    QString type;
    QString key;
    QMap<QString, QString> fields;   // 键小写，含 type/key

    // 扩展元数据（不写入 .bib）
    QString uid;
    QString source = QStringLiteral("local");
    QString libraryId;
    QString pdfPath;
    QStringList tags;
    QMap<QString, QString> extra;

    QString get(const QString& name, const QString& fallback = {}) const;
    QString title() const { return get(QStringLiteral("title")); }
    QString year() const { return get(QStringLiteral("year")); }
    QString doi() const { return doiNormalized(get(QStringLiteral("doi"))); }
    QStringList authors() const;
    QString fingerprint() const;
    QString toBib() const;
    QString display() const;

    /** 从旁车 JSON 恢复扩展字段。 */
    void applyMeta(const QJsonObject& meta);
    /** 导出扩展字段为 JSON。 */
    QJsonObject toMeta() const;
};

} // namespace PaperStudio::Bib
