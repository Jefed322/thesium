#pragma once

#include "BibEntry.h"

#include <QList>

namespace PaperStudio::Bib {

struct ParseIssue {
    int line = 0;
    QString message;
};

struct ParseResult {
    QList<BibEntry> entries;
    QList<ParseIssue> issues;
    QMap<QString, QString> macros;
};

/** 字符级 BibTeX 解析：支持嵌套花括号、@string 宏、# 拼接、注释。 */
ParseResult parseBib(const QString& text);

/** 序列化条目列表为 .bib 文本。 */
QString writeBib(const QList<BibEntry>& entries);

} // namespace PaperStudio::Bib
