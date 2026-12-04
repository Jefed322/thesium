#pragma once

#include "BibEntry.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PaperStudio::Bib {

/** 导入结果：entries 为规范化后的文献，issues 为可展示的解析提示。 */
struct ImportResult {
    QVector<BibEntry> entries;
    QStringList issues;

    bool ok() const { return !entries.isEmpty() && issues.isEmpty(); }
};

/**
 * 纯函数式参考文献导入器：.bib / .enw / .ris。
 * 不访问网络、不写库；QByteArray 入口与文件路径入口行为一致。
 */
class ReferenceImporter {
public:
    enum class Format {
        Auto,
        Bib,
        Enw,
        Ris,
        Nbib,    // PubMed / NLM
        Ciw,     // Web of Science
        Unknown
    };

    static ImportResult fromFile(const QString& path, Format hint = Format::Auto);
    static ImportResult fromData(const QByteArray& data, Format hint = Format::Auto);

    static Format detectFormat(const QByteArray& data, const QString& path = QString());
    static QString formatName(Format format);

    static ImportResult parseBibData(const QByteArray& data);
    static ImportResult parseEnwData(const QByteArray& data);
    static ImportResult parseRisData(const QByteArray& data);
    static ImportResult parseNbibData(const QByteArray& data);
    static ImportResult parseCiwData(const QByteArray& data);

private:
    static QByteArray stripBom(QByteArray data);
    static QString textOf(const QByteArray& data);
};

} // namespace PaperStudio::Bib
