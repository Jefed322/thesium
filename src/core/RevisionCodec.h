#pragma once

#include "RevisionLayer.h"
#include <QString>
#include <QVector>

namespace paper {

/**
 * 写回式 track-changes 编解码器（6.0.0）。
 *
 * 标记写进 canonical .tex，随文件保存，不再只依赖 .paperstudio 旁车：
 *   \tsins{id}{插入文本}   编译后显示插入文本
 *   \tsdel{id}{删除文本}   编译后隐藏删除文本
 *
 * 导言区由 ensurePreamble 幂等注入 \providecommand 定义，保证 Tectonic/LaTeX
 * 直接编译不报 undefined control sequence。所有操作都是纯函数：输入源码、
 * 返回源码 + 变更描述；调用方用 DocumentModel::applyEdit 落盘，享受单步撤销。
 */
struct RevisionMark {
    enum class Kind { Insert, Delete };

    Kind kind = Kind::Insert;
    QString id;
    QString author;
    QString text;
    int start = 0;       // 整个 \ts...{...}{...} 的源码起点
    int end = 0;         // 右开
    int textStart = 0;   // 第二个花括号内的文本起点
    int textEnd = 0;
};

struct RevisionEdit {
    bool valid = false;
    int pos = 0;
    int removed = 0;
    QString inserted;
    QString label;

    /** 变换后的完整源码；调用方可用 applyEdit(pos, removed, inserted) 或直接替换。 */
    QString source;
};

class RevisionCodec {
public:
    /** 宏名，供 SourceMap 识别并着色。 */
    static QString insertCommand() { return QStringLiteral("tsins"); }
    static QString deleteCommand() { return QStringLiteral("tsdel"); }

    /** 是否已包含写回标记（快速门禁）。 */
    static bool hasMarks(const QString& source);

    /** 注入宏定义后的源码（纯函数，供调用方预览）。 */
    static QString ensurePreambleSource(const QString& source);

    /** 扫描全部标记；畸形/嵌套失衡的标记跳过，不影响其余结果。 */
    static QVector<RevisionMark> parse(const QString& source);

    /** 按 id 查单个标记。 */
    static bool find(const QString& source, const QString& id, RevisionMark* out = nullptr);

    /**
     * 幂等注入导言区宏定义。
     * 已有 \begin{document}：注入到其前；没有说明是片段，注入到开头。
     * 已定义（出现 \providecommand{\tsins} 或 \newcommand{\tsins}）则不重复。
     */
    static RevisionEdit ensurePreamble(const QString& source);

    /** 在 pos 处把 removed 个字符标记为删除。 */
    static RevisionEdit markDelete(const QString& source, int pos, int removed,
                                   const QString& id, const QString& author);

    /** 在 pos 处插入一段标记为新增的文本。 */
    static RevisionEdit markInsert(const QString& source, int pos, const QString& text,
                                   const QString& id, const QString& author);

    /** 接受：insert 去壳留文本，delete 整段移除。 */
    static RevisionEdit accept(const QString& source, const QString& id);

    /** 拒绝：insert 整段移除，delete 去壳留原文。 */
    static RevisionEdit reject(const QString& source, const QString& id);

    /** 接受全部 / 拒绝全部，按源码位置降序返回，便于逐条应用。 */
    static QVector<RevisionEdit> acceptAll(const QString& source);
    static QVector<RevisionEdit> rejectAll(const QString& source);

    /** 生成稳定 id（调用方也可自带）。 */
    static QString newId(const QString& author = QString());
};

} // namespace paper
