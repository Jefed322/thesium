#include "SmartGroup.h"

#include <QHash>
#include <QJsonValue>
#include <QRegularExpression>

namespace PaperStudio::Bib {

namespace {

QStringList knownFields() {
    return {
        QString::fromLatin1(SmartField::Title),
        QString::fromLatin1(SmartField::Author),
        QString::fromLatin1(SmartField::Year),
        QString::fromLatin1(SmartField::Journal),
        QString::fromLatin1(SmartField::Keywords),
        QString::fromLatin1(SmartField::Abstract),
        QString::fromLatin1(SmartField::Key),
        QString::fromLatin1(SmartField::Doi),
        QString::fromLatin1(SmartField::Notes),
        QString::fromLatin1(SmartField::Tags),
        QString::fromLatin1(SmartField::Rating),
        QString::fromLatin1(SmartField::Read),
        QString::fromLatin1(SmartField::Attachment),
    };
}

QStringList knownOps() {
    return {
        QString::fromLatin1(SmartOp::Contains),
        QString::fromLatin1(SmartOp::NotContains),
        QString::fromLatin1(SmartOp::Equals),
        QString::fromLatin1(SmartOp::StartsWith),
        QString::fromLatin1(SmartOp::EndsWith),
        QString::fromLatin1(SmartOp::Greater),
        QString::fromLatin1(SmartOp::Less),
        QString::fromLatin1(SmartOp::GreaterEqual),
        QString::fromLatin1(SmartOp::LessEqual),
        QString::fromLatin1(SmartOp::IsEmpty),
        QString::fromLatin1(SmartOp::NotEmpty),
    };
}

/** 字段取文本；rating/read/attachment 返回可比较的数值字符串。 */
QString textOf(const BibEntry& entry, const QString& field) {
    if (field == QLatin1String(SmartField::Title)) return entry.title();
    if (field == QLatin1String(SmartField::Author)) return entry.get(QStringLiteral("author"));
    if (field == QLatin1String(SmartField::Year)) return entry.year();
    if (field == QLatin1String(SmartField::Journal)) {
        const QString j = entry.get(QStringLiteral("journal"));
        return j.isEmpty() ? entry.get(QStringLiteral("booktitle")) : j;
    }
    if (field == QLatin1String(SmartField::Keywords)) return entry.get(QStringLiteral("keywords"));
    if (field == QLatin1String(SmartField::Abstract)) return entry.get(QStringLiteral("abstract"));
    if (field == QLatin1String(SmartField::Key)) return entry.key;
    if (field == QLatin1String(SmartField::Doi)) return entry.doi();
    if (field == QLatin1String(SmartField::Notes)) return entry.notes;
    if (field == QLatin1String(SmartField::Tags)) return entry.tags.join(QChar('\x1f'));
    if (field == QLatin1String(SmartField::Rating)) return QString::number(entry.rating);
    if (field == QLatin1String(SmartField::Read)) return entry.read ? QStringLiteral("1") : QStringLiteral("0");
    if (field == QLatin1String(SmartField::Attachment)) {
        return (entry.attachments.isEmpty() && entry.pdfPath.isEmpty())
            ? QStringLiteral("0") : QStringLiteral("1");
    }
    return {};
}

bool isNumericField(const QString& field) {
    return field == QLatin1String(SmartField::Year)
        || field == QLatin1String(SmartField::Rating)
        || field == QLatin1String(SmartField::Read)
        || field == QLatin1String(SmartField::Attachment);
}

QString joinName(SmartJoin join) {
    return join == SmartJoin::All ? QStringLiteral("all") : QStringLiteral("any");
}

SmartJoin joinFromName(const QString& name) {
    return name.compare(QStringLiteral("any"), Qt::CaseInsensitive) == 0
        ? SmartJoin::Any : SmartJoin::All;
}

} // namespace

QStringList smartFieldNames() { return knownFields(); }
QStringList smartOpNames() { return knownOps(); }

// ---------------- SmartRule ----------------

bool SmartRule::isValid(QString* error) const {
    if (!knownFields().contains(field)) {
        if (error) *error = QStringLiteral("未知的规则字段：%1").arg(field);
        return false;
    }
    if (!knownOps().contains(op)) {
        if (error) *error = QStringLiteral("未知的规则运算符：%1").arg(op);
        return false;
    }
    const bool needsValue = op != QLatin1String(SmartOp::IsEmpty)
        && op != QLatin1String(SmartOp::NotEmpty);
    if (needsValue && value.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("规则「%1」缺少比较值").arg(field);
        return false;
    }
    if (isNumericField(field)) {
        const bool numericOp = op == QLatin1String(SmartOp::Greater)
            || op == QLatin1String(SmartOp::Less)
            || op == QLatin1String(SmartOp::GreaterEqual)
            || op == QLatin1String(SmartOp::LessEqual);
        if (numericOp) {
            bool ok = false;
            value.trimmed().toDouble(&ok);
            if (!ok) {
                if (error) *error = QStringLiteral("字段「%1」需要数值比较值").arg(field);
                return false;
            }
        }
    }
    return true;
}

bool SmartRule::matches(const BibEntry& entry) const {
    const QString actual = textOf(entry, field);

    if (op == QLatin1String(SmartOp::IsEmpty)) return actual.trimmed().isEmpty();
    if (op == QLatin1String(SmartOp::NotEmpty)) return !actual.trimmed().isEmpty();

    const QString needle = value.trimmed();

    // 数值比较：任一侧非数值即不命中，避免把空年份当成 0 误判。
    const bool numericOp = op == QLatin1String(SmartOp::Greater)
        || op == QLatin1String(SmartOp::Less)
        || op == QLatin1String(SmartOp::GreaterEqual)
        || op == QLatin1String(SmartOp::LessEqual);
    if (numericOp) {
        bool okA = false, okB = false;
        const double a = actual.trimmed().toDouble(&okA);
        const double b = needle.toDouble(&okB);
        if (!okA || !okB) return false;
        if (op == QLatin1String(SmartOp::Greater)) return a > b;
        if (op == QLatin1String(SmartOp::Less)) return a < b;
        if (op == QLatin1String(SmartOp::GreaterEqual)) return a >= b;
        return a <= b;
    }

    if (op == QLatin1String(SmartOp::Equals)) {
        return actual.compare(needle, Qt::CaseInsensitive) == 0;
    }
    if (op == QLatin1String(SmartOp::Contains)) {
        return actual.contains(needle, Qt::CaseInsensitive);
    }
    if (op == QLatin1String(SmartOp::NotContains)) {
        return !actual.contains(needle, Qt::CaseInsensitive);
    }
    if (op == QLatin1String(SmartOp::StartsWith)) {
        return actual.startsWith(needle, Qt::CaseInsensitive);
    }
    if (op == QLatin1String(SmartOp::EndsWith)) {
        return actual.endsWith(needle, Qt::CaseInsensitive);
    }
    return false;
}

QJsonObject SmartRule::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("field"), field);
    obj.insert(QStringLiteral("op"), op);
    obj.insert(QStringLiteral("value"), value);
    return obj;
}

SmartRule SmartRule::fromJson(const QJsonObject& obj) {
    SmartRule r;
    r.field = obj.value(QStringLiteral("field")).toString(QString::fromLatin1(SmartField::Title));
    r.op = obj.value(QStringLiteral("op")).toString(QString::fromLatin1(SmartOp::Contains));
    r.value = obj.value(QStringLiteral("value")).toString();
    return r;
}

QString SmartRule::describe() const {
    static const QHash<QString, QString> opLabels {
        {QString::fromLatin1(SmartOp::Contains), QStringLiteral("包含")},
        {QString::fromLatin1(SmartOp::NotContains), QStringLiteral("不包含")},
        {QString::fromLatin1(SmartOp::Equals), QStringLiteral("等于")},
        {QString::fromLatin1(SmartOp::StartsWith), QStringLiteral("开头是")},
        {QString::fromLatin1(SmartOp::EndsWith), QStringLiteral("结尾是")},
        {QString::fromLatin1(SmartOp::Greater), QStringLiteral("大于")},
        {QString::fromLatin1(SmartOp::Less), QStringLiteral("小于")},
        {QString::fromLatin1(SmartOp::GreaterEqual), QStringLiteral("不小于")},
        {QString::fromLatin1(SmartOp::LessEqual), QStringLiteral("不大于")},
        {QString::fromLatin1(SmartOp::IsEmpty), QStringLiteral("为空")},
        {QString::fromLatin1(SmartOp::NotEmpty), QStringLiteral("非空")},
    };
    const QString label = opLabels.value(op, op);
    const bool noValue = op == QLatin1String(SmartOp::IsEmpty)
        || op == QLatin1String(SmartOp::NotEmpty);
    return noValue ? QStringLiteral("%1 %2").arg(field, label)
                   : QStringLiteral("%1 %2「%3」").arg(field, label, value);
}

// ---------------- SmartGroup ----------------

bool SmartGroup::isValid(QString* error) const {
    if (id.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("智能分组缺少 id");
        return false;
    }
    if (rules.isEmpty()) {
        if (error) *error = QStringLiteral("智能分组至少需要一条规则");
        return false;
    }
    for (const SmartRule& r : rules) {
        QString ruleError;
        if (!r.isValid(&ruleError)) {
            if (error) *error = ruleError;
            return false;
        }
    }
    return true;
}

bool SmartGroup::matches(const BibEntry& entry) const {
    if (rules.isEmpty()) return false;
    if (join == SmartJoin::All) {
        for (const SmartRule& r : rules) {
            if (!r.matches(entry)) return false;
        }
        return true;
    }
    for (const SmartRule& r : rules) {
        if (r.matches(entry)) return true;
    }
    return false;
}

QJsonObject SmartGroup::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("join"), joinName(join));
    QJsonArray arr;
    for (const SmartRule& r : rules) arr.append(r.toJson());
    obj.insert(QStringLiteral("rules"), arr);
    return obj;
}

SmartGroup SmartGroup::fromJson(const QJsonObject& obj) {
    SmartGroup g;
    g.id = obj.value(QStringLiteral("id")).toString();
    g.name = obj.value(QStringLiteral("name")).toString();
    g.join = joinFromName(obj.value(QStringLiteral("join")).toString());
    const QJsonArray arr = obj.value(QStringLiteral("rules")).toArray();
    for (const QJsonValue& v : arr) g.rules << SmartRule::fromJson(v.toObject());
    return g;
}

QString SmartGroup::describe() const {
    QStringList parts;
    for (const SmartRule& r : rules) parts << r.describe();
    const QString sep = join == SmartJoin::All ? QStringLiteral(" 且 ") : QStringLiteral(" 或 ");
    return parts.join(sep);
}

// ---------------- SmartGroupSet ----------------

bool SmartGroupSet::add(const SmartGroup& group, QString* error) {
    if (!group.isValid(error)) return false;
    for (int i = 0; i < m_groups.size(); ++i) {
        if (m_groups.at(i).id == group.id) {
            m_groups[i] = group;
            return true;
        }
    }
    m_groups << group;
    return true;
}

bool SmartGroupSet::remove(const QString& id) {
    for (int i = 0; i < m_groups.size(); ++i) {
        if (m_groups.at(i).id == id) {
            m_groups.removeAt(i);
            return true;
        }
    }
    return false;
}

bool SmartGroupSet::rename(const QString& id, const QString& name) {
    for (SmartGroup& g : m_groups) {
        if (g.id == id) {
            g.name = name;
            return true;
        }
    }
    return false;
}

bool SmartGroupSet::contains(const QString& id) const {
    for (const SmartGroup& g : m_groups) {
        if (g.id == id) return true;
    }
    return false;
}

SmartGroup SmartGroupSet::find(const QString& id) const {
    for (const SmartGroup& g : m_groups) {
        if (g.id == id) return g;
    }
    return {};
}

QStringList SmartGroupSet::ids() const {
    QStringList out;
    for (const SmartGroup& g : m_groups) out << g.id;
    return out;
}

QStringList SmartGroupSet::keysOf(const QString& id, const QList<BibEntry>& entries) const {
    const SmartGroup g = find(id);
    if (g.id.isEmpty()) return {};
    QStringList keys;
    for (const BibEntry& e : entries) {
        if (e.trashed) continue;
        if (g.matches(e)) keys << e.key;
    }
    keys.sort();
    return keys;
}

QJsonArray SmartGroupSet::toJson() const {
    QJsonArray arr;
    for (const SmartGroup& g : m_groups) arr.append(g.toJson());
    return arr;
}

void SmartGroupSet::fromJson(const QJsonArray& arr) {
    m_groups.clear();
    for (const QJsonValue& v : arr) {
        const SmartGroup g = SmartGroup::fromJson(v.toObject());
        // 落盘数据可能来自旧版本或被手工改坏，非法分组直接跳过而不是让整库加载失败。
        if (g.isValid()) m_groups << g;
    }
}

} // namespace PaperStudio::Bib
