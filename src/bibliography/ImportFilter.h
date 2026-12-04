#pragma once

#include "ReferenceImporter.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace PaperStudio::Bib {

/** 导入过滤器：格式 + 字段预处理规则，对应 EndNote 的 Import Filter。 */
struct ImportFilter {
    QString id;
    QString name;
    ReferenceImporter::Format format = ReferenceImporter::Format::Auto;
    QStringList suffixes;
    QString note;
    bool fixedBookToJournal = false;  // EndNote Import 的 %B→%J 修复
    bool builtIn = true;

    QJsonObject toJson() const;
    static ImportFilter fromJson(const QJsonObject& obj);
};

/** 过滤器注册表：内置过滤器 + 用户重命名/新增，QSettings 持久化。 */
class ImportFilterRegistry {
public:
    static ImportFilterRegistry& instance();

    QList<ImportFilter> filters() const { return m_filters; }
    ImportFilter find(const QString& id) const;
    QStringList ids() const;

    /** 新增或覆盖用户过滤器（内置 id 只允许改名，不允许覆盖规则）。 */
    bool install(const ImportFilter& filter, QString* error = nullptr);
    bool rename(const QString& id, const QString& newName);
    void resetToDefaults();

    /** 用过滤器导入文件（含预处理）。 */
    ImportResult import(const QString& path, const QString& filterId);

    /** 应用预处理规则到导入结果（如 %B→%J 修复）。 */
    static void applyPreprocessing(ImportResult* result, const ImportFilter& filter);

private:
    ImportFilterRegistry();
    void load();
    void save() const;
    QList<ImportFilter> m_filters;
};

} // namespace PaperStudio::Bib
