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

/** 本机已安装的一个引擎实例（6.1.5）。 */
struct InstalledEngine {
    QString profileId;      // tectonic / xelatex
    QString path;           // 可执行文件绝对路径
    QString version;        // 0.15.0 / 3.141592653-2.6-0.999996
    QString distribution;   // TeX Live 2024 / MiKTeX 24.1 / Tectonic
    /** 形如「TeX Live 2024（XeLaTeX）」，用于界面展示。 */
    QString displayName() const;
};

/** 编译引擎配置档案：默认 Tectonic，可选外部 XeLaTeX。 */
class EngineProfileResolver {
public:
    static QList<EngineProfile> defaults();
    static EngineProfile resolve(const QString& id, const QString& enginePath = {});
    static QStringList buildArgs(const QString& id, const QString& texPath,
                                 const QString& outdir, bool synctex);
    static QByteArray encodeSource(const QString& source, const QString& encoding);

    /**
     * 扫描本机已安装的 TeX 引擎（6.1.5）。
     *
     * 只做「找得到 + 能报版本」两件事，不碰宏包缓存与网络，通常 < 2 s：
     *   - PATH 里的 xelatex / tectonic
     *   - TeX Live：C:/texlive/<year>/bin/windows、/Library/TeX/texbin、/usr/local/texlive/<year>/bin/<arch>
     *   - MiKTeX：%LOCALAPPDATA%\Programs\MiKTeX、%ProgramFiles%\MiKTeX*
     *
     * 结果按「TeX Live / MiKTeX 优先、Tectonic 次之」排序，便于直接取第一条。
     */
    static QList<InstalledEngine> detectInstalledEngines(int versionTimeoutMs = 2500);

    /** 候选路径清单（不检查是否存在，便于单测）。 */
    static QStringList xelatexCandidates();
    static QStringList tectonicCandidates();

    /** 从 `xelatex --version` 输出识别发行版，例如「TeX Live 2024」。 */
    static QString parseDistribution(const QString& versionOutput);
    /** 从 `--version` 输出提取版本号；无法识别时返回空串。 */
    static QString parseVersion(const QString& versionOutput);

    /** 源码用到的参考文献工具：biber / bibtex / 空（未使用参考文献）。 */
    static QString bibliographyTool(const QString& source);
};

} // namespace paper
