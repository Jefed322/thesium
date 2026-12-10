#pragma once

#include "BibEntry.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

enum class IssueLevel { Info, Warning, Error };

struct ValidationIssue {
    IssueLevel level = IssueLevel::Warning;
    QString field;      // BibTeX 字段名；管理字段用 rating/notes/tags 等
    QString message;
};

struct ValidationReport {
    QList<ValidationIssue> issues;

    bool hasErrors() const;
    bool hasWarnings() const;
    bool ok() const { return !hasErrors(); }
    QStringList messages(IssueLevel minLevel = IssueLevel::Info) const;
    /** 面向状态栏的一行摘要；无问题时返回空串。 */
    QString summary() const;
};

QString issueLevelName(IssueLevel level);

/** 引用键合法性：非空、无空白与花括号逗号、不以数字开头以外的非 ASCII 陷阱。 */
bool isValidCitationKey(const QString& key, QString* error = nullptr);

/** DOI 归一化后是否符合 10.xxxx/... 形态。 */
bool isValidDoi(const QString& doi);

/**
 * 校验一条文献：必填字段、类型合法性、年份/页码/卷期数值、DOI 形态、
 * 引用键合法性、附件路径存在性（仅 Warning）。
 *
 * 纯函数，不访问文献库，便于编辑对话框实时提示与批量体检复用。
 */
ValidationReport validateEntry(const BibEntry& entry, bool checkFiles = false);

/** BibTeX 常见条目类型；用于类型合法性提示。 */
QStringList standardEntryTypes();

} // namespace PaperStudio::Bib
