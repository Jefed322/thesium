#pragma once

#include "BibEntry.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

/** 智能分组支持的字段。 */
namespace SmartField {
inline constexpr const char* Title = "title";
inline constexpr const char* Author = "author";
inline constexpr const char* Year = "year";
inline constexpr const char* Journal = "journal";
inline constexpr const char* Keywords = "keywords";
inline constexpr const char* Abstract = "abstract";
inline constexpr const char* Key = "key";
inline constexpr const char* Doi = "doi";
inline constexpr const char* Notes = "notes";
inline constexpr const char* Tags = "tags";
inline constexpr const char* Rating = "rating";
inline constexpr const char* Read = "read";
inline constexpr const char* Attachment = "attachment";
} // namespace SmartField

/** 智能分组支持的运算符。 */
namespace SmartOp {
inline constexpr const char* Contains = "contains";
inline constexpr const char* NotContains = "notContains";
inline constexpr const char* Equals = "equals";
inline constexpr const char* StartsWith = "startsWith";
inline constexpr const char* EndsWith = "endsWith";
inline constexpr const char* Greater = "gt";
inline constexpr const char* Less = "lt";
inline constexpr const char* GreaterEqual = "gte";
inline constexpr const char* LessEqual = "lte";
inline constexpr const char* IsEmpty = "isEmpty";
inline constexpr const char* NotEmpty = "notEmpty";
} // namespace SmartOp

/** 单条规则：字段 + 运算符 + 值。 */
struct SmartRule {
    QString field = QString::fromLatin1(SmartField::Title);
    QString op = QString::fromLatin1(SmartOp::Contains);
    QString value;

    /** 规则自身是否合法（未知字段/运算符视为非法）。 */
    bool isValid(QString* error = nullptr) const;
    bool matches(const BibEntry& entry) const;

    QJsonObject toJson() const;
    static SmartRule fromJson(const QJsonObject& obj);
    /** 面向用户的一句话描述。 */
    QString describe() const;
};

enum class SmartJoin { All, Any };

/**
 * 智能分组（EndNote Smart Group 等价）：按规则自动维护成员。
 *
 * 成员不落盘——每次求值都基于当前库内容，因此条目变更后分组自动更新。
 */
struct SmartGroup {
    QString id;
    QString name;
    SmartJoin join = SmartJoin::All;
    QList<SmartRule> rules;

    bool isValid(QString* error = nullptr) const;
    bool matches(const BibEntry& entry) const;

    QJsonObject toJson() const;
    static SmartGroup fromJson(const QJsonObject& obj);
    QString describe() const;
};

/** 智能分组集合：随旁车 meta 持久化。 */
class SmartGroupSet {
public:
    QList<SmartGroup> groups() const { return m_groups; }
    void setGroups(const QList<SmartGroup>& groups) { m_groups = groups; }

    /** 新增或覆盖同 id 分组；规则非法时拒绝。 */
    bool add(const SmartGroup& group, QString* error = nullptr);
    bool remove(const QString& id);
    bool rename(const QString& id, const QString& name);
    bool contains(const QString& id) const;
    SmartGroup find(const QString& id) const;
    QStringList ids() const;

    /** 求某分组当前命中的引用键（升序）。 */
    QStringList keysOf(const QString& id, const QList<BibEntry>& entries) const;

    QJsonArray toJson() const;
    void fromJson(const QJsonArray& arr);

private:
    QList<SmartGroup> m_groups;
};

/** 支持的字段/运算符清单，供 UI 下拉与校验复用。 */
QStringList smartFieldNames();
QStringList smartOpNames();

} // namespace PaperStudio::Bib
