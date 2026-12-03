#include "StyleManager.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>

namespace paper {
namespace convert {

namespace {

const char kStyleBegin[] = "% PAPERSTUDIO_STYLE_BEGIN";
const char kStyleEnd[] = "% PAPERSTUDIO_STYLE_END";

QJsonObject profileToJson(const StyleProfile& profile) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), profile.id);
    object.insert(QStringLiteral("name"), profile.name);
    object.insert(QStringLiteral("fontFamily"), profile.fontFamily);
    object.insert(QStringLiteral("fontSizePt"), profile.fontSizePt);
    object.insert(QStringLiteral("lineSpacing"), profile.lineSpacing);
    object.insert(QStringLiteral("topMarginMm"), profile.topMarginMm);
    object.insert(QStringLiteral("bottomMarginMm"), profile.bottomMarginMm);
    object.insert(QStringLiteral("leftMarginMm"), profile.leftMarginMm);
    object.insert(QStringLiteral("rightMarginMm"), profile.rightMarginMm);
    object.insert(QStringLiteral("bibliographyStyle"), profile.bibliographyStyle);
    object.insert(QStringLiteral("extraPreamble"), profile.extraPreamble);
    return object;
}

StyleProfile profileFromJson(const QJsonObject& object) {
    StyleProfile profile;
    profile.id = object.value(QStringLiteral("id")).toString();
    profile.name = object.value(QStringLiteral("name")).toString();
    profile.fontFamily = object.value(QStringLiteral("fontFamily")).toString();
    profile.fontSizePt = object.value(QStringLiteral("fontSizePt")).toInt(12);
    profile.lineSpacing = object.value(QStringLiteral("lineSpacing")).toDouble(1.25);
    profile.topMarginMm = object.value(QStringLiteral("topMarginMm")).toInt(25);
    profile.bottomMarginMm = object.value(QStringLiteral("bottomMarginMm")).toInt(25);
    profile.leftMarginMm = object.value(QStringLiteral("leftMarginMm")).toInt(30);
    profile.rightMarginMm = object.value(QStringLiteral("rightMarginMm")).toInt(25);
    profile.bibliographyStyle = object.value(QStringLiteral("bibliographyStyle"))
        .toString(QStringLiteral("GBT7714-2005"));
    profile.extraPreamble = object.value(QStringLiteral("extraPreamble")).toString();
    return profile;
}

void removeExistingStyleBlock(QString* source) {
    if (!source) return;
    const int start = source->indexOf(QLatin1String(kStyleBegin));
    if (start < 0) return;
    int cursor = source->indexOf(QChar('\n'), start);
    if (cursor < 0) cursor = start;
    const int end = source->indexOf(QLatin1String(kStyleEnd), cursor);
    if (end < 0) {
        source->remove(start, source->size() - start);
        return;
    }
    int after = source->indexOf(QChar('\n'), end);
    after = (after < 0) ? source->size() : after + 1;
    source->remove(start, after - start);
}

} // namespace

StyleManager::StyleManager(QString userFile)
    : m_userFile(std::move(userFile)) {
    if (m_userFile.isEmpty()) m_userFile = defaultUserFile();
    QDir().mkpath(QFileInfo(m_userFile).absolutePath());
    loadBuiltins();
    loadUserProfiles();
}

QString StyleManager::defaultUserFile() {
    return QDir(QStandardPaths::writableLocation(
                    QStandardPaths::AppLocalDataLocation))
        .absoluteFilePath(QStringLiteral("styles.json"));
}

void StyleManager::loadBuiltins() {
    StyleProfile gbt;
    gbt.id = QStringLiteral("builtin-gbt7714");
    gbt.name = QStringLiteral("中文学位论文（GB/T 7714）");
    gbt.fontFamily = QStringLiteral("SimSun");
    gbt.builtin = true;
    m_profiles.append(gbt);

    StyleProfile apa;
    apa.id = QStringLiteral("builtin-apa7");
    apa.name = QStringLiteral("英文期刊（APA 7）");
    apa.fontFamily = QStringLiteral("Times New Roman");
    apa.fontSizePt = 11;
    apa.lineSpacing = 2.0;
    apa.topMarginMm = 25;
    apa.bottomMarginMm = 25;
    apa.leftMarginMm = 25;
    apa.rightMarginMm = 25;
    apa.bibliographyStyle = QStringLiteral("apacite");
    apa.builtin = true;
    m_profiles.append(apa);

    StyleProfile ieee;
    ieee.id = QStringLiteral("builtin-ieee");
    ieee.name = QStringLiteral("IEEE 会议论文");
    ieee.fontFamily = QStringLiteral("Times New Roman");
    ieee.fontSizePt = 10;
    ieee.lineSpacing = 1.0;
    ieee.topMarginMm = 20;
    ieee.bottomMarginMm = 20;
    ieee.leftMarginMm = 20;
    ieee.rightMarginMm = 20;
    ieee.bibliographyStyle = QStringLiteral("IEEEtran");
    ieee.builtin = true;
    m_profiles.append(ieee);
}

void StyleManager::loadUserProfiles() {
    QFile file(m_userFile);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isArray()) return;
    for (const QJsonValue& value : document.array()) {
        StyleProfile profile = profileFromJson(value.toObject());
        if (!profile.id.isEmpty()) m_profiles.append(profile);
    }
}

void StyleManager::reload() {
    m_profiles.clear();
    loadBuiltins();
    loadUserProfiles();
}

QVector<StyleProfile> StyleManager::profiles() const {
    return m_profiles;
}

StyleProfile StyleManager::find(const QString& id) const {
    for (const StyleProfile& profile : m_profiles) {
        if (profile.id == id) return profile;
    }
    return StyleProfile();
}

bool StyleManager::persist(QString* error) const {
    QJsonArray array;
    for (const StyleProfile& profile : m_profiles) {
        if (!profile.builtin) array.append(profileToJson(profile));
    }
    QSaveFile file(m_userFile);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) *error = file.errorString();
        return false;
    }
    return true;
}

bool StyleManager::saveProfile(const StyleProfile& input, QString* error) {
    if (input.id.startsWith(QStringLiteral("builtin-"))) {
        if (error) *error = QStringLiteral("内置样式不可覆盖");
        return false;
    }
    StyleProfile profile = input;
    if (profile.name.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("样式名称不能为空");
        return false;
    }
    if (profile.id.isEmpty()) {
        profile.id = QStringLiteral("user:")
            + QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    bool replaced = false;
    for (StyleProfile& existing : m_profiles) {
        if (existing.id == profile.id) {
            existing = profile;
            replaced = true;
            break;
        }
    }
    if (!replaced) m_profiles.append(profile);
    if (!persist(error)) {
        reload();
        return false;
    }
    return true;
}

bool StyleManager::removeProfile(const QString& id, QString* error) {
    if (!id.startsWith(QStringLiteral("user:"))) {
        if (error) *error = QStringLiteral("内置样式不可删除");
        return false;
    }
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles.at(i).id == id) {
            m_profiles.removeAt(i);
            return persist(error);
        }
    }
    if (error) *error = QStringLiteral("未找到该样式");
    return false;
}

QString StyleManager::preamble(const StyleProfile& profile) {
    QString block = QLatin1String(kStyleBegin);
    block += QStringLiteral(" %1\n").arg(profile.id);
    block += QStringLiteral("\\usepackage[top=%1mm,bottom=%2mm,left=%3mm,right=%4mm]{geometry}\n")
        .arg(profile.topMarginMm).arg(profile.bottomMarginMm)
        .arg(profile.leftMarginMm).arg(profile.rightMarginMm);
    if (!profile.fontFamily.isEmpty()) {
        block += QStringLiteral("\\usepackage{fontspec}\n")
            + QStringLiteral("\\setmainfont{%1}\n").arg(profile.fontFamily);
    }
    block += QStringLiteral("\\fontsize{%1pt}{%2pt}\\selectfont\n")
        .arg(profile.fontSizePt)
        .arg(qRound(profile.fontSizePt * profile.lineSpacing * 10.0) / 10.0);
    block += QStringLiteral("\\linespread{%1}\n")
        .arg(QString::number(profile.lineSpacing, 'f', 2));
    if (!profile.bibliographyStyle.isEmpty()) {
        block += QStringLiteral("\\bibliographystyle{%1}\n")
            .arg(profile.bibliographyStyle);
    }
    if (!profile.extraPreamble.isEmpty()) {
        block += profile.extraPreamble;
        if (!profile.extraPreamble.endsWith(QChar('\n'))) block += QChar('\n');
    }
    block += QLatin1String(kStyleEnd);
    block += QChar('\n');
    return block;
}

QString StyleManager::applyToSource(const QString& source,
                                    const StyleProfile& profile) {
    QString result = source;
    removeExistingStyleBlock(&result);

    const QString preambleText = preamble(profile);
    const QString beginDoc = QStringLiteral("\\begin{document}");
    const int pos = result.indexOf(beginDoc);
    if (pos < 0) return preambleText + result;
    result.insert(pos, preambleText);
    return result;
}

} // namespace convert
} // namespace paper
