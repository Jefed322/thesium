#include "LossReport.h"

#include <QJsonObject>
#include <QStringList>

namespace paper {
namespace convert {

QString lossSeverityName(LossSeverity severity) {
    switch (severity) {
    case LossSeverity::Info: return QStringLiteral("提示");
    case LossSeverity::Warning: return QStringLiteral("警告");
    case LossSeverity::Error: return QStringLiteral("错误");
    }
    return QStringLiteral("提示");
}

void LossReport::add(const QString& code, const QString& message,
                     const QString& detail, LossSeverity severity) {
    LossItem item;
    item.code = code;
    item.message = message;
    item.detail = detail;
    item.severity = severity;
    m_items.append(item);
}

void LossReport::addInfo(const QString& code, const QString& message,
                         const QString& detail) {
    add(code, message, detail, LossSeverity::Info);
}

void LossReport::addWarning(const QString& code, const QString& message,
                            const QString& detail) {
    add(code, message, detail, LossSeverity::Warning);
}

void LossReport::addError(const QString& code, const QString& message,
                          const QString& detail) {
    add(code, message, detail, LossSeverity::Error);
}

bool LossReport::hasErrors() const {
    for (const LossItem& item : m_items) {
        if (item.severity == LossSeverity::Error) return true;
    }
    return false;
}

bool LossReport::hasWarnings() const {
    for (const LossItem& item : m_items) {
        if (item.severity == LossSeverity::Warning) return true;
    }
    return false;
}

QString LossReport::toPlainText() const {
    if (m_items.isEmpty()) return QStringLiteral("未发现转换损耗项。");
    QStringList lines;
    for (const LossItem& item : m_items) {
        QString line = QStringLiteral("[%1] %2")
            .arg(lossSeverityName(item.severity), item.message);
        if (!item.detail.isEmpty()) line += QStringLiteral("：") + item.detail;
        lines.append(line);
    }
    return lines.join(QChar('\n'));
}

QString LossReport::toHtml() const {
    QString html = QStringLiteral("<ul>");
    for (const LossItem& item : m_items) {
        html += QStringLiteral("<li><b>[%1]</b> %2")
            .arg(lossSeverityName(item.severity), item.message.toHtmlEscaped());
        if (!item.detail.isEmpty()) {
            html += QStringLiteral("<br><span style='color:#666'>")
                + item.detail.toHtmlEscaped() + QStringLiteral("</span>");
        }
        html += QStringLiteral("</li>");
    }
    if (m_items.isEmpty()) {
        html += QStringLiteral("<li>未发现转换损耗项。</li>");
    }
    html += QStringLiteral("</ul>");
    return html;
}

QJsonArray LossReport::toJson() const {
    QJsonArray array;
    for (const LossItem& item : m_items) {
        QJsonObject object;
        object.insert(QStringLiteral("code"), item.code);
        object.insert(QStringLiteral("message"), item.message);
        object.insert(QStringLiteral("detail"), item.detail);
        object.insert(QStringLiteral("severity"),
                      static_cast<int>(item.severity));
        array.append(object);
    }
    return array;
}

LossReport LossReport::fromJson(const QJsonArray& json) {
    LossReport report;
    for (const QJsonValue& value : json) {
        const QJsonObject object = value.toObject();
        LossItem item;
        item.code = object.value(QStringLiteral("code")).toString();
        item.message = object.value(QStringLiteral("message")).toString();
        item.detail = object.value(QStringLiteral("detail")).toString();
        const int severity = object.value(QStringLiteral("severity")).toInt(
            static_cast<int>(LossSeverity::Warning));
        item.severity = (severity >= static_cast<int>(LossSeverity::Info)
                         && severity <= static_cast<int>(LossSeverity::Error))
            ? static_cast<LossSeverity>(severity)
            : LossSeverity::Warning;
        report.m_items.append(item);
    }
    return report;
}

} // namespace convert
} // namespace paper
