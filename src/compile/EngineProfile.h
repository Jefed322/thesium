#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace paper {

struct EngineProfile {
    QString id;
    QString name;
    QString executable;
    QString description;
};

/** 编译引擎配置档案：默认 Tectonic，可选外部 XeLaTeX。 */
class EngineProfileResolver {
public:
    static QList<EngineProfile> defaults();
    static EngineProfile resolve(const QString& id, const QString& enginePath = {});
    static QStringList buildArgs(const QString& id, const QString& texPath,
                                 const QString& outdir, bool synctex);
    static QByteArray encodeSource(const QString& source, const QString& encoding);
};

} // namespace paper
