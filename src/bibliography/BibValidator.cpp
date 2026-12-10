#include "BibValidator.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace PaperStudio::Bib {

namespace {

const QRegularExpression& doiRegex() {
    static const QRegularExpression re(QStringLiteral("^10\\.\\d{4,9}/\\S+$"));
    return re;
}

const QRegularExpression& pagesRegex() {
    static const QRegularExpression re(QStringLiteral("^\\s*\\d+\\s*[-–—]+\\s*\\d+\\s*$"));
    return re;
}

const QRegularExpression& keyForbiddenRegex() {
    // BibTeX 键里不允许空白与 , { } \ " @ # % ~ 以及控制字符。
    static const QRegularExpression re(QStringLiteral("[\\s,{}\\\\\"@#%~\\x00-\\x1f]"));
    return re;
}

void add(ValidationReport* report, IssueLevel level, const QString& field, const QString& msg) {
    report->issues << ValidationIssue{level, field, msg};
}

} // namespace

QString issueLevelName(IssueLevel level) {
    switch (level) {
    case IssueLevel::Info: return QStringLiteral("提示");
    case IssueLevel::Warning: return QStringLiteral("警告");
    case IssueLevel::Error: return QStringLiteral("错误");
    }
    return QStringLiteral("提示");
}

bool ValidationReport::hasErrors() const {
    for (const ValidationIssue& i : issues) {
        if (i.level == IssueLevel::Error) return true;
    }
    return false;
}

bool ValidationReport::hasWarnings() const {
    for (const ValidationIssue& i : issues) {
        if (i.level == IssueLevel::Warning) return true;
    }
    return false;
}

QStringList ValidationReport::messages(IssueLevel minLevel) const {
    QStringList out;
    for (const ValidationIssue& i : issues) {
        if (static_cast<int>(i.level) < static_cast<int>(minLevel)) continue;
        out << QStringLiteral("[%1] %2%3")
                   .arg(issueLevelName(i.level),
                        i.field.isEmpty() ? QString() : i.field + QStringLiteral("："),
                        i.message);
    }
    return out;
}

QString ValidationReport::summary() const {
    if (issues.isEmpty()) return {};
    int errors = 0, warnings = 0;
    for (const ValidationIssue& i : issues) {
        if (i.level == IssueLevel::Error) ++errors;
        else if (i.level == IssueLevel::Warning) ++warnings;
    }
    QStringList parts;
    if (errors > 0) parts << QStringLiteral("%1 个错误").arg(errors);
    if (warnings > 0) parts << QStringLiteral("%1 个警告").arg(warnings);
    if (parts.isEmpty()) parts << QStringLiteral("%1 条提示").arg(issues.size());
    return parts.join(QStringLiteral("，"));
}

QStringList standardEntryTypes() {
    return {
        QStringLiteral("article"), QStringLiteral("book"), QStringLiteral("booklet"),
        QStringLiteral("conference"), QStringLiteral("inbook"), QStringLiteral("incollection"),
        QStringLiteral("inproceedings"), QStringLiteral("manual"), QStringLiteral("mastersthesis"),
        QStringLiteral("misc"), QStringLiteral("phdthesis"), QStringLiteral("proceedings"),
        QStringLiteral("techreport"), QStringLiteral("unpublished"),
        // biblatex 常用扩展类型
        QStringLiteral("online"), QStringLiteral("dataset"), QStringLiteral("software"),
        QStringLiteral("thesis"), QStringLiteral("report"), QStringLiteral("patent"),
        QStringLiteral("periodical"), QStringLiteral("collection"), QStringLiteral("reference"),
    };
}

bool isValidCitationKey(const QString& key, QString* error) {
    const QString k = key.trimmed();
    if (k.isEmpty()) {
        if (error) *error = QStringLiteral("引用键不能为空");
        return false;
    }
    if (k != key) {
        if (error) *error = QStringLiteral("引用键首尾不能有空白");
        return false;
    }
    if (keyForbiddenRegex().match(k).hasMatch()) {
        if (error) *error = QStringLiteral("引用键不能包含空白、逗号或花括号等字符");
        return false;
    }
    if (k.size() > 200) {
        if (error) *error = QStringLiteral("引用键过长（超过 200 字符）");
        return false;
    }
    return true;
}

bool isValidDoi(const QString& doi) {
    const QString d = doiNormalized(doi);
    if (d.isEmpty()) return false;
    return doiRegex().match(d).hasMatch();
}

ValidationReport validateEntry(const BibEntry& entry, bool checkFiles) {
    ValidationReport report;

    // ---- 引用键 ----
    QString keyError;
    if (!isValidCitationKey(entry.key, &keyError)) {
        add(&report, IssueLevel::Error, QStringLiteral("key"), keyError);
    }

    // ---- 类型 ----
    const QString type = entry.type.trimmed().toLower();
    if (type.isEmpty()) {
        add(&report, IssueLevel::Warning, QStringLiteral("type"),
            QStringLiteral("缺少条目类型，将按 misc 处理"));
    } else if (!standardEntryTypes().contains(type)) {
        add(&report, IssueLevel::Info, QStringLiteral("type"),
            QStringLiteral("非常见条目类型「%1」，请确认样式支持").arg(type));
    }

    // ---- 必填字段 ----
    if (entry.title().trimmed().isEmpty()) {
        add(&report, IssueLevel::Error, QStringLiteral("title"),
            QStringLiteral("题名不能为空"));
    }
    if (entry.get(QStringLiteral("author")).trimmed().isEmpty()
        && entry.get(QStringLiteral("editor")).trimmed().isEmpty()) {
        add(&report, IssueLevel::Warning, QStringLiteral("author"),
            QStringLiteral("缺少作者或编者"));
    }

    // ---- 年份 ----
    const QString year = entry.year().trimmed();
    if (year.isEmpty()) {
        add(&report, IssueLevel::Warning, QStringLiteral("year"),
            QStringLiteral("缺少年份，著者-出版年制引用会显示 n.d."));
    } else {
        bool ok = false;
        const int y = year.toInt(&ok);
        if (!ok) {
            add(&report, IssueLevel::Error, QStringLiteral("year"),
                QStringLiteral("年份「%1」不是四位数字").arg(year));
        } else if (y < 1000 || y > 2999) {
            add(&report, IssueLevel::Warning, QStringLiteral("year"),
                QStringLiteral("年份「%1」超出合理范围").arg(year));
        }
    }

    // ---- 出处 ----
    const QString journal = entry.get(QStringLiteral("journal")).trimmed();
    const QString booktitle = entry.get(QStringLiteral("booktitle")).trimmed();
    if (type == QLatin1String("article") && journal.isEmpty()) {
        add(&report, IssueLevel::Warning, QStringLiteral("journal"),
            QStringLiteral("article 类型缺少期刊名"));
    }
    if (type == QLatin1String("inproceedings") && booktitle.isEmpty()) {
        add(&report, IssueLevel::Warning, QStringLiteral("booktitle"),
            QStringLiteral("inproceedings 类型缺少会议/论文集名"));
    }

    // ---- DOI ----
    const QString rawDoi = entry.get(QStringLiteral("doi")).trimmed();
    if (!rawDoi.isEmpty() && !isValidDoi(rawDoi)) {
        add(&report, IssueLevel::Warning, QStringLiteral("doi"),
            QStringLiteral("DOI「%1」不符合 10.xxxx/... 形态").arg(rawDoi));
    }

    // ---- 页码 ----
    const QString pages = entry.get(QStringLiteral("pages")).trimmed();
    if (!pages.isEmpty() && !pagesRegex().match(pages).hasMatch()) {
        add(&report, IssueLevel::Info, QStringLiteral("pages"),
            QStringLiteral("页码「%1」不是「起-止」形态，部分样式会原样输出").arg(pages));
    }

    // ---- 卷期 ----
    for (const QString& numericField : {QStringLiteral("volume"), QStringLiteral("number")}) {
        const QString v = entry.get(numericField).trimmed();
        if (v.isEmpty()) continue;
        bool ok = false;
        v.toInt(&ok);
        if (!ok) {
            add(&report, IssueLevel::Info, numericField,
                QStringLiteral("「%1」不是纯数字").arg(v));
        }
    }

    // ---- 管理字段 ----
    if (entry.rating < 0 || entry.rating > 5) {
        add(&report, IssueLevel::Warning, QStringLiteral("rating"),
            QStringLiteral("星级应在 0–5 之间"));
    }
    if (entry.trashed && entry.deletedAt.trimmed().isEmpty()) {
        add(&report, IssueLevel::Info, QStringLiteral("deletedAt"),
            QStringLiteral("回收站条目缺少删除时间"));
    }

    // ---- 附件 ----
    if (checkFiles) {
        if (!entry.pdfPath.trimmed().isEmpty() && !QFileInfo::exists(entry.pdfPath)) {
            add(&report, IssueLevel::Warning, QStringLiteral("pdfPath"),
                QStringLiteral("PDF 文件不存在：%1").arg(entry.pdfPath));
        }
        for (const QString& p : entry.attachments) {
            if (p.trimmed().isEmpty()) continue;
            if (!QFileInfo::exists(p)) {
                add(&report, IssueLevel::Warning, QStringLiteral("attachments"),
                    QStringLiteral("附件不存在：%1").arg(p));
            }
        }
    }

    return report;
}

} // namespace PaperStudio::Bib
