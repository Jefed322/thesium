#include "SnippetManager.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace paper {

SnippetManager::SnippetManager() : m_snippets(defaults()) {}

QList<Snippet> SnippetManager::defaults() {
    return {
        {QStringLiteral("cite"), QStringLiteral("\\cite{}"), 6},
        {QStringLiteral("ref"), QStringLiteral("\\ref{}"), 5},
        {QStringLiteral("fig"), QStringLiteral("\\includegraphics{}"), 17},
        {QStringLiteral("eq"), QStringLiteral("\\begin{equation}\n\n\\end{equation}"), 18},
        {QStringLiteral("tab"), QStringLiteral("\\begin{tabular}{ccc}\n\n\\end{tabular}"), 23},
    };
}

bool SnippetManager::expand(const QString& typedPrefix, QString* expansion,
                            int* cursorOffset) const {
    for (const Snippet& snippet : m_snippets) {
        if (typedPrefix == snippet.trigger || typedPrefix.endsWith(snippet.trigger)) {
            if (expansion) *expansion = snippet.expansion;
            if (cursorOffset) *cursorOffset = snippet.cursorOffset >= 0
                                                  ? snippet.cursorOffset
                                                  : snippet.expansion.size();
            return true;
        }
    }
    return false;
}

bool SnippetManager::load(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取片段文件");
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    QList<Snippet> loaded;
    for (const QJsonValue& value : doc.array()) {
        const QJsonObject object = value.toObject();
        loaded.append({object.value(QStringLiteral("trigger")).toString(),
                       object.value(QStringLiteral("expansion")).toString(),
                       object.value(QStringLiteral("cursorOffset")).toInt(-1)});
    }
    m_snippets = loaded;
    if (error) error->clear();
    return true;
}

bool SnippetManager::save(const QString& path, QString* error) const {
    QJsonArray array;
    for (const Snippet& snippet : m_snippets) {
        QJsonObject object;
        object.insert(QStringLiteral("trigger"), snippet.trigger);
        object.insert(QStringLiteral("expansion"), snippet.expansion);
        object.insert(QStringLiteral("cursorOffset"), snippet.cursorOffset);
        array.append(object);
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("无法写入片段文件");
        return false;
    }
    file.write(QJsonDocument(array).toJson());
    file.close();
    if (error) error->clear();
    return true;
}

} // namespace paper
