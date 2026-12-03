#pragma once

#include "BibEntry.h"

#include <QList>
#include <QMap>
#include <QString>

namespace PaperStudio::Bib {

/** 生成 citation key：模板 ${author:lower}${year} 等，中文姓氏拼音转写。 */
class CitationKeyGenerator {
public:
    explicit CitationKeyGenerator(QString templateText = QStringLiteral("${author:lower}${year}"));

    QString render(const BibEntry& entry) const;
    /** 批量生成，返回 {旧 key: 新 key}，自动处理冲突与 BBT 稳定 key。 */
    QMap<QString, QString> regenerate(const QList<BibEntry>& entries, bool preserveExisting = true) const;

    static QString makeUnique(const QString& base, const QList<QString>& used);
    static bool isBbtStableKey(const QString& key);

    /** 中文姓氏 → 拼音（内置常用表，避免外部依赖）。 */
    static QString chineseSurnamePinyin(const QString& surname);

private:
    QString m_template;
};

} // namespace PaperStudio::Bib
