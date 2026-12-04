#pragma once

#include "BibEntry.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

/** 从 PDF 文本层中提取 DOI（可能多个）。 */
QStringList extractDoiFromText(const QString& text);

/** 从 PDF 文件提取 DOI：优先前两页文本；扫描件无文本层时返回空。 */
QStringList extractDoiFromPdf(const QString& path, QString* error = nullptr);

struct PdfImportOutcome {
    QList<BibEntry> entries;      // 成功识别的条目
    QStringList unresolved;       // 未识别 DOI 的文件路径
    QStringList issues;
};

/**
 * 文件夹批量导入：对每个 PDF 尝试 DOI 提取；命中时由调用方用在线补全生成题录。
 * 本函数只负责枚举文件与提取标识，不做网络请求。
 */
PdfImportOutcome importPdfFolder(const QString& dirPath, bool recursive = false);

/** 按文件名推断标题（DOI 识别失败时的兜底提示）。 */
QString titleFromPdfFileName(const QString& path);

} // namespace PaperStudio::Bib
