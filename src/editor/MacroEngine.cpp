#include "MacroEngine.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace paper {

void MacroEngine::startRecording() {
    m_recording = true;
    m_buffer.clear();
}

void MacroEngine::recordInsert(const QString& text, int position) {
    if (!m_recording) return;
    m_buffer.append({QStringLiteral("insert"), text, position});
}

void MacroEngine::recordKey(const QString& key) {
    if (!m_recording) return;
    m_buffer.append({QStringLiteral("key"), key, 0});
}

Macro MacroEngine::stopRecording(const QString& name) {
    m_recording = false;
    Macro macro;
    macro.name = name;
    macro.actions = m_buffer;
    m_buffer.clear();
    for (int i = 0; i < m_macros.size(); ++i) {
        if (m_macros.at(i).name == name) {
            m_macros[i] = macro;
            return macro;
        }
    }
    m_macros << macro;
    return macro;
}

QString MacroEngine::replay(const QString& source, int position, const QString& name) const {
    QString result = source;
    int cursor = qBound(0, position, result.size());
    for (const Macro& macro : m_macros) {
        if (macro.name != name) continue;
        for (const MacroAction& action : macro.actions) {
            if (action.kind == QStringLiteral("insert")) {
                const int pos = action.position >= 0 ? qBound(0, action.position, result.size())
                                                     : cursor;
                result.insert(pos, action.text);
                if (action.position < 0) cursor = pos + action.text.size();
            } else if (action.kind == QStringLiteral("key")) {
                if (action.text == QStringLiteral("Backspace") && cursor > 0) {
                    result.remove(cursor - 1, 1);
                    --cursor;
                } else if (action.text == QStringLiteral("Left")) {
                    cursor = qMax(0, cursor - 1);
                } else if (action.text == QStringLiteral("Right")) {
                    cursor = qMin(result.size(), cursor + 1);
                }
            } else if (action.kind == QStringLiteral("move")) {
                cursor = qBound(0, action.position, result.size());
            }
        }
        return result;
    }
    return result;
}

QJsonObject MacroEngine::toJson(const Macro& macro) {
    QJsonObject object;
    object.insert(QStringLiteral("name"), macro.name);
    QJsonArray actions;
    for (const MacroAction& action : macro.actions) {
        QJsonObject item;
        item.insert(QStringLiteral("kind"), action.kind);
        item.insert(QStringLiteral("text"), action.text);
        item.insert(QStringLiteral("position"), action.position);
        actions.append(item);
    }
    object.insert(QStringLiteral("actions"), actions);
    return object;
}

Macro MacroEngine::fromJson(const QJsonObject& object) {
    Macro macro;
    macro.name = object.value(QStringLiteral("name")).toString();
    for (const QJsonValue& value : object.value(QStringLiteral("actions")).toArray()) {
        const QJsonObject item = value.toObject();
        macro.actions.append({item.value(QStringLiteral("kind")).toString(),
                              item.value(QStringLiteral("text")).toString(),
                              item.value(QStringLiteral("position")).toInt()});
    }
    return macro;
}

bool MacroEngine::load(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取宏文件");
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    m_macros.clear();
    for (const QJsonValue& value : doc.array()) m_macros << fromJson(value.toObject());
    if (error) error->clear();
    return true;
}

bool MacroEngine::save(const QString& path, QString* error) const {
    QJsonArray array;
    for (const Macro& macro : m_macros) array.append(toJson(macro));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法写入宏文件");
        return false;
    }
    file.write(QJsonDocument(array).toJson());
    file.close();
    if (error) error->clear();
    return true;
}

} // namespace paper
