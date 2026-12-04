#pragma once

#include <QString>
#include <QVector>

namespace paper {
namespace convert {

struct TemplateRecord {
    QString id;
    QString name;
    QString category;
    QString description;
    QString content;
    bool builtin = false;
    QString path;
    QString org;         // 学校 / 项目
    QString sourceUrl;   // 官方模板来源
    QString previewPath; // :/templates/... 或本地图片
    QString license;
    QString kind;        // thesis / proposal / report / cv-*
    QString language;    // zh / en
};

/**
 * 论文模板库：内置模板 + 用户目录中的 .tex 模板。
 * 用户模板不覆盖内置模板，同名时以 id 区分。
 */
class TemplateLibrary {
public:
    explicit TemplateLibrary(QString userDir = {});

    static QString defaultUserDir();

    QVector<TemplateRecord> templates() const;
    TemplateRecord find(const QString& id) const;

    bool addUserTemplate(const QString& name, const QString& content,
                         QString* error = nullptr);
    bool removeUserTemplate(const QString& id, QString* error = nullptr);

    /**
     * 套用模板：保留 current 的正文（document 环境内部），
     * 用模板的导言区替换当前导言区；无 document 环境时只返回模板正文壳。
     */
    static QString apply(const QString& current, const TemplateRecord& templateRecord);

    /** 返回模板的完整起始稿（用于“从模板新建”）。 */
    static QString instantiate(const TemplateRecord& templateRecord);

    /**
     * 智能整篇套用：识别 current 的章节标题与正文，按模板结构匹配替换；
     * 未匹配的章节原文追加，表格/图片/引用原样保留。
     * summary 返回“识别 N 个标题、匹配 M 处”等可读结果。
     */
    static QString instantiateWithContent(const QString& current,
                                          const TemplateRecord& templateRecord,
                                          QString* summary = nullptr);

private:
    void loadUserTemplates();
    static QVector<TemplateRecord> builtinTemplates();

    QString m_userDir;
    QVector<TemplateRecord> m_templates;
};

} // namespace convert
} // namespace paper
