#pragma once

#include <QString>
#include <QVector>

namespace paper {
namespace convert {

struct StyleProfile {
    QString id;
    QString name;
    QString fontFamily;
    int fontSizePt = 12;
    double lineSpacing = 1.25;
    int topMarginMm = 25;
    int bottomMarginMm = 25;
    int leftMarginMm = 30;
    int rightMarginMm = 25;
    QString bibliographyStyle = QStringLiteral("GBT7714-2005");
    QString extraPreamble;
    bool builtin = false;
};

/**
 * 论文样式管理：内置/用户样式配置的持久化与 LaTeX 导言区生成。
 * 样式以“标记块”的形式写入源码，重复套用会替换旧块，不会叠加。
 */
class StyleManager {
public:
    explicit StyleManager(QString userFile = {});

    static QString defaultUserFile();

    QVector<StyleProfile> profiles() const;
    StyleProfile find(const QString& id) const;

    bool saveProfile(const StyleProfile& profile, QString* error = nullptr);
    bool removeProfile(const QString& id, QString* error = nullptr);
    void reload();

    static QString preamble(const StyleProfile& profile);
    static QString applyToSource(const QString& source, const StyleProfile& profile);

private:
    void loadBuiltins();
    void loadUserProfiles();
    bool persist(QString* error) const;

    QString m_userFile;
    QVector<StyleProfile> m_profiles;
};

} // namespace convert
} // namespace paper
