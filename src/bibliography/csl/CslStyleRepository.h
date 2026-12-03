#pragma once

#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PaperStudio::Bib::csl {

/** 样式描述。不内置 citeproc-js；外部 .csl 只记录路径与元数据。 */
struct CslStyle {
    QString id;
    QString name;
    QString type = QStringLiteral("author-date"); // numeric | author-date
    QString description;
    QString cslPath;   // 可选：外部 .csl 文件路径
    bool builtin = false;

    bool isValid() const { return !id.isEmpty(); }
    QJsonObject toJson() const;
    static CslStyle fromJson(const QJsonObject& object);
};

/** 内置样式描述 + 可选外部 .csl 文件加载，无网络访问。 */
class CslStyleRepository {
public:
    CslStyleRepository();

    QVector<CslStyle> styles() const;
    QStringList ids() const;
    QStringList names() const;
    bool contains(const QString& id) const;
    CslStyle style(const QString& id) const;
    QString cslPath(const QString& id) const;

    bool registerStyle(const CslStyle& style);
    /** 返回 {成功, 错误信息}；失败信息同时写入 lastError。 */
    QPair<bool, QString> loadExternal(const QString& path);
    QString lastError() const;

    static QVector<CslStyle> builtinStyles();

private:
    QMap<QString, CslStyle> m_styles;
    QString m_lastError;
};

} // namespace PaperStudio::Bib::csl
