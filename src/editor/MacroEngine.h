#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QVector>

namespace paper {

struct MacroAction {
    QString kind; // insert | key | move
    QString text;
    int position = 0;
};

struct Macro {
    QString name;
    QVector<MacroAction> actions;
};

/** TeXstudio 风格宏：录制插入/按键动作，回放到源码。 */
class MacroEngine {
public:
    void startRecording();
    bool isRecording() const { return m_recording; }
    void recordInsert(const QString& text, int position);
    void recordKey(const QString& key);
    Macro stopRecording(const QString& name);

    QString replay(const QString& source, int position, const QString& name) const;
    QList<Macro> macros() const { return m_macros; }

    bool load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

private:
    static QJsonObject toJson(const Macro& macro);
    static Macro fromJson(const QJsonObject& object);

    bool m_recording = false;
    QVector<MacroAction> m_buffer;
    QList<Macro> m_macros;
};

} // namespace paper
