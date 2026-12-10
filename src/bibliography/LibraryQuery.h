#pragma once

#include "BibEntry.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <Qt>

namespace PaperStudio::Bib {

/** 检索字段范围。Any 表示除 key/doi/notes/tags 外的全部 BibTeX 字段。 */
enum class QueryField {
    Any,
    Title,
    Author,
    Year,
    Journal,
    Keywords,
    Abstract,
    Key,
    Doi,
    Notes,
    Tags
};

/** 多短语组合方式。Phrase 表示把输入当作一个不可拆分的短语。 */
enum class MatchMode { All, Any, Phrase };

enum class ReadFilter { Any, Read, Unread };

enum class SortField { Relevance, Title, Author, Year, Journal, Rating, Key };

QString queryFieldName(QueryField field);
QueryField queryFieldFromName(const QString& name);

/**
 * 结构化文献检索与筛选（EndNote「Advanced Search / 快速搜索」等价）。
 *
 * 纯值类型，不持有库引用：matches()/score() 是纯函数，便于单测与 UI 复用。
 * 检索覆盖 .bib 字段与旁车 meta（标签、笔记、星级、已读、附件、分组）。
 */
struct LibraryQuery {
    // ---- 关键词 ----
    QStringList phrases;                 // 已拆分的短语；Phrase 模式下只有 1 项
    MatchMode mode = MatchMode::All;
    QueryField field = QueryField::Any;
    bool caseSensitive = false;

    // ---- 筛选（全部为「与」关系，空/零值表示不限）----
    QString groupId;                     // 叶子分组 id
    QStringList tags;                    // 条目需包含全部给定标签
    int minRating = 0;                   // 星级下限 0..5
    ReadFilter read = ReadFilter::Any;
    int yearFrom = 0;                    // 含；0 = 不限
    int yearTo = 0;                      // 含；0 = 不限
    bool requireAttachment = false;      // 必须有 PDF/附件
    bool onlyTrashed = false;            // 只看回收站

    // ---- 排序与截断 ----
    SortField sort = SortField::Relevance;
    Qt::SortOrder order = Qt::AscendingOrder;
    int limit = -1;                      // <0 表示不截断

    /** 没有任何关键词与筛选条件。 */
    bool isEmpty() const;
    /** 仅有筛选、没有关键词（此时排序不应按相关度）。 */
    bool hasPhrases() const { return !phrases.isEmpty(); }

    /**
     * 从搜索框文本构造查询。
     * 支持 `author:smith`、`year:2020`、`tag:待精读` 前缀语法与双引号短语；
     * 无法识别的前缀按普通关键词处理。
     */
    static LibraryQuery fromText(const QString& text);

    /** 关键词命中得分；未命中任何短语返回 0。 */
    double score(const BibEntry& entry) const;
    /** 关键词 + 筛选全部通过。 */
    bool matches(const BibEntry& entry) const;

private:
    QStringList fieldValues(const BibEntry& entry) const;
    bool passesFilters(const BibEntry& entry) const;
};

/** 在给定条目集合上执行查询：过滤 → 打分 → 排序 → 截断。 */
QList<BibEntry> runQuery(const QList<BibEntry>& entries, const LibraryQuery& query);

} // namespace PaperStudio::Bib
