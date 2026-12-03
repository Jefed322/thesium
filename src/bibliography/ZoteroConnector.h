#pragma once

#include "BibEntry.h"

#include <QString>

namespace PaperStudio::Bib {

/** 导入 Better BibTeX 自动导出的 .bib（保留稳定 key）。 */
QList<BibEntry> importBbtBib(const QString& path, QString* error = nullptr);

/** 只读导入 Zotero SQLite（绝不修改用户数据库）。 */
QList<BibEntry> importZoteroSqlite(const QString& dbPath, QString* error = nullptr, int limit = -1);

} // namespace PaperStudio::Bib
