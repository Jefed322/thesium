#include "CslStyleRepository.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace PaperStudio::Bib::csl {

QJsonObject CslStyle::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("type"), type);
    object.insert(QStringLiteral("description"), description);
    if (!cslPath.isEmpty()) object.insert(QStringLiteral("cslPath"), cslPath);
    object.insert(QStringLiteral("builtin"), builtin);
    return object;
}

CslStyle CslStyle::fromJson(const QJsonObject& object) {
    CslStyle style;
    style.id = object.value(QStringLiteral("id")).toString();
    style.name = object.value(QStringLiteral("name")).toString();
    style.type = object.value(QStringLiteral("type")).toString(QStringLiteral("author-date"));
    style.description = object.value(QStringLiteral("description")).toString();
    style.cslPath = object.value(QStringLiteral("cslPath")).toString();
    style.builtin = object.value(QStringLiteral("builtin")).toBool(false);
    return style;
}

CslStyleRepository::CslStyleRepository() {
    for (const CslStyle& style : builtinStyles()) registerStyle(style);
}

QVector<CslStyle> CslStyleRepository::builtinStyles() {
    QVector<CslStyle> styles;
    CslStyle gbt;
    gbt.id = QStringLiteral("gbt7714-2015-numeric");
    gbt.name = QStringLiteral("GB/T 7714-2015 (numeric)");
    gbt.type = QStringLiteral("numeric");
    gbt.description = QStringLiteral("Chinese national bibliography standard, numeric citations.");
    gbt.builtin = true;
    styles.append(gbt);

    CslStyle apa;
    apa.id = QStringLiteral("apa7");
    apa.name = QStringLiteral("APA 7th edition");
    apa.type = QStringLiteral("author-date");
    apa.description = QStringLiteral("APA 7th edition author-date style.");
    apa.builtin = true;
    styles.append(apa);

    CslStyle mla;
    mla.id = QStringLiteral("mla9");
    mla.name = QStringLiteral("MLA 9th edition");
    mla.type = QStringLiteral("author-date");
    mla.description = QStringLiteral("MLA 9th edition author-page style.");
    mla.builtin = true;
    styles.append(mla);

    CslStyle chicago;
    chicago.id = QStringLiteral("chicago");
    chicago.name = QStringLiteral("Chicago Notes and Bibliography");
    chicago.type = QStringLiteral("numeric");
    chicago.description = QStringLiteral("Chicago notes and bibliography style.");
    chicago.builtin = true;
    styles.append(chicago);

    CslStyle ieee;
    ieee.id = QStringLiteral("ieee");
    ieee.name = QStringLiteral("IEEE");
    ieee.type = QStringLiteral("numeric");
    ieee.description = QStringLiteral("IEEE numeric citation style.");
    ieee.builtin = true;
    styles.append(ieee);
    return styles;
}

QVector<CslStyle> CslStyleRepository::styles() const {
    QVector<CslStyle> result;
    for (auto it = m_styles.constBegin(); it != m_styles.constEnd(); ++it) result.append(it.value());
    return result;
}

QStringList CslStyleRepository::ids() const {
    QStringList result;
    for (auto it = m_styles.constBegin(); it != m_styles.constEnd(); ++it) result << it.key();
    return result;
}

QStringList CslStyleRepository::names() const {
    QStringList result;
    for (auto it = m_styles.constBegin(); it != m_styles.constEnd(); ++it) result << it.value().name;
    return result;
}

bool CslStyleRepository::contains(const QString& id) const {
    return m_styles.contains(id);
}

CslStyle CslStyleRepository::style(const QString& id) const {
    return m_styles.value(id);
}

QString CslStyleRepository::cslPath(const QString& id) const {
    return m_styles.value(id).cslPath;
}

bool CslStyleRepository::registerStyle(const CslStyle& style) {
    if (!style.isValid()) {
        m_lastError = QStringLiteral("CSL style id must not be empty.");
        return false;
    }
    m_styles.insert(style.id, style);
    m_lastError.clear();
    return true;
}

namespace {

QString tagText(const QString& xml, const QString& tag) {
    const QRegularExpression pattern(QStringLiteral("<%1[^>]*>(.*?)</%2>")
                                         .arg(tag, tag),
                                     QRegularExpression::CaseInsensitiveOption |
                                         QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch match = pattern.match(xml);
    if (!match.hasMatch()) return QString();
    QString value = match.captured(1);
    value.replace(QRegularExpression(QStringLiteral("<[^>]+>")), QString());
    return value.simplified();
}

} // namespace

QPair<bool, QString> CslStyleRepository::loadExternal(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        m_lastError = QStringLiteral("Cannot open CSL style file: ") + path;
        return {false, m_lastError};
    }
    const QString xml = QString::fromUtf8(file.readAll());
    file.close();
    if (!xml.contains(QStringLiteral("<style"), Qt::CaseInsensitive)) {
        m_lastError = QStringLiteral("File is not a CSL style: ") + path;
        return {false, m_lastError};
    }

    CslStyle style;
    const QRegularExpression styleTag(QStringLiteral("<style\\b[^>]*>"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch root = styleTag.match(xml);
    const QString rootTag = root.hasMatch() ? root.captured(0) : QString();
    const QRegularExpression idPattern(QStringLiteral("\\bid=\"([^\"]+)\""));
    const QRegularExpressionMatch idMatch = idPattern.match(rootTag);
    const QRegularExpression classPattern(QStringLiteral("\\bclass=\"([^\"]+)\""));
    const QRegularExpressionMatch classMatch = classPattern.match(rootTag);

    style.id = idMatch.hasMatch() ? idMatch.captured(1) : QFileInfo(path).completeBaseName();
    style.name = tagText(xml, QStringLiteral("title"));
    if (style.name.isEmpty()) style.name = QFileInfo(path).completeBaseName();
    style.description = tagText(xml, QStringLiteral("summary"));
    if (style.description.isEmpty()) {
        style.description = QStringLiteral("External CSL style: ") + QFileInfo(path).fileName();
    }

    const QString cssClass = classMatch.hasMatch() ? classMatch.captured(1).toLower() : QString();
    const QString lowerId = style.id.toLower();
    if (cssClass.contains(QStringLiteral("note")) || cssClass.contains(QStringLiteral("numeric")) ||
        lowerId.contains(QStringLiteral("ieee")) || lowerId.contains(QStringLiteral("gbt")) ||
        lowerId.contains(QStringLiteral("numeric"))) {
        style.type = QStringLiteral("numeric");
    } else {
        style.type = QStringLiteral("author-date");
    }
    style.cslPath = QFileInfo(path).absoluteFilePath();
    style.builtin = false;

    if (!registerStyle(style)) return {false, m_lastError};
    m_lastError.clear();
    return {true, QString()};
}

QString CslStyleRepository::lastError() const {
    return m_lastError;
}

} // namespace PaperStudio::Bib::csl
