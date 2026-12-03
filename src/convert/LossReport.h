#pragma once

#include <QJsonArray>
#include <QString>
#include <QVector>

namespace paper {
namespace convert {

enum class LossSeverity {
    Info = 0,
    Warning = 1,
    Error = 2,
};

QString lossSeverityName(LossSeverity severity);

struct LossItem {
    QString code;
    QString message;
    QString detail;
    LossSeverity severity = LossSeverity::Warning;
};

/**
 * 转换损耗报告：记录 Pandoc/Word 往返中无法无损保留的结构。
 * 纯数据类，不依赖 UI；可序列化到 JSON 供日志或任务活动记录。
 */
class LossReport {
public:
    void add(const QString& code, const QString& message,
             const QString& detail = QString(),
             LossSeverity severity = LossSeverity::Warning);

    void addInfo(const QString& code, const QString& message,
                 const QString& detail = QString());
    void addWarning(const QString& code, const QString& message,
                    const QString& detail = QString());
    void addError(const QString& code, const QString& message,
                  const QString& detail = QString());

    const QVector<LossItem>& items() const { return m_items; }
    int count() const { return m_items.size(); }
    bool isEmpty() const { return m_items.isEmpty(); }
    bool hasErrors() const;
    bool hasWarnings() const;

    QString toPlainText() const;
    QString toHtml() const;
    QJsonArray toJson() const;

    static LossReport fromJson(const QJsonArray& json);
    void clear() { m_items.clear(); }

private:
    QVector<LossItem> m_items;
};

} // namespace convert
} // namespace paper
