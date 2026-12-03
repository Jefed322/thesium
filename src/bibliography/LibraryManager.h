#pragma once

#include <QString>

namespace PaperStudio::Bib {

/** 当前生效的文献库/缓存位置。 */
struct LibraryScope {
    QString bibPath;
    QString metaPath;
    QString cachePath;
    QString projectDir;
    QString label;
};

/**
 * 多项目库隔离：项目模式下把 .bib 与检索缓存放到项目目录下
 * <project>/.paperstudio/，无项目文件时回退到全局库。
 * 只解析路径，不执行 IO，便于单测。
 */
class LibraryManager {
public:
    enum class Mode { Global, Project };

    LibraryManager(QString globalBibPath, QString globalCachePath = {});

    void setMode(Mode mode) { m_mode = mode; }
    Mode mode() const { return m_mode; }

    /** 传空路径表示当前无项目（回到全局库）。 */
    void setProjectFile(const QString& texPath);
    QString projectDir() const { return m_projectDir; }

    LibraryScope activeScope() const;

    static QString projectBibPath(const QString& projectDir);
    static QString projectCachePath(const QString& projectDir);
    static QString globalCachePath(const QString& globalBibPath);

private:
    Mode m_mode = Mode::Project;
    QString m_globalBibPath;
    QString m_globalCachePath;
    QString m_projectDir;
};

} // namespace PaperStudio::Bib
