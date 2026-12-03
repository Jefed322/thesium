#pragma once

#include "AstNode.h"
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace paper {

/** 节点在可视化视图中的可编辑类别。 */
enum class NodeEditKind {
    Text,        // 普通文本
    Heading,     // 标题内容
    Emphasis,    // 强调内容
    Caption,     // 图题/表题内容
    Math,        // 公式内容
    Structural,  // 环境：内容由子节点承载，仅属性可改
    Placeholder, // 引用/标签/列表项标记
    Opaque       // 未知或原样片段：可在专用面板中编辑原始 LaTeX
};

/** 节点的编辑能力描述（供 UI 决定展示哪些控件）。 */
struct NodeCapability {
    bool textEditable = false;
    bool propertiesEditable = false;
    NodeEditKind kind = NodeEditKind::Opaque;
    QString nodeType;
    QString reason;
    QString text;                // 当前可编辑文本
    int textStart = 0;           // 源码中可编辑区间 [textStart, textEnd)
    int textEnd = 0;
    QString cmd;                 // heading/emphasis 当前命令
    QString env;                 // environment 当前环境名
    int level = 0;               // heading 层级
    QString key;                 // label/ref 当前 key
    QStringList keys;            // cite 当前 keys
    QString label;               // item 可选标签
    QString path;                // includegraphics 路径
    QString width;               // includegraphics 宽度
    QStringList properties;      // 可修改的属性名
    bool rawEditable = false;    // 是否允许编辑整段原始 LaTeX（opaque/verbatim/注释）
    QString rawText;             // 当前原始片段
    int rawStart = 0;            // 源码中原始片段区间 [rawStart, rawEnd)
    int rawEnd = 0;
};

/** 一条源码区间替换指令。 */
struct NodeEdit {
    bool ok = false;
    QString error;
    int pos = 0;
    int removed = 0;
    QString inserted;
    QString label;
    int cursorAfter = -1;
    QString targetNodeId;
};

/**
 * 节点编辑编译器：把“可视化节点操作”翻译为 canonical 源码区间替换。
 * 不直接修改 DocumentModel，也不持有状态，便于单测与复用。
 */
class NodeEditor {
public:
    static NodeCapability capability(const AstNode* node, const QString& source);

    /** 替换节点的可编辑文本；裸 } 自动转义，防止破坏命令外壳。 */
    static NodeEdit replaceText(const QString& source, const AstNode* node,
                                const QString& newText);

    /** 整段替换原始 LaTeX 片段；逐字节写回，不做文本转义。 */
    static NodeEdit replaceRaw(const QString& source, const AstNode* node,
                               const QString& newRaw);

    /** 删除整个引用节点（\cite...），与拒绝空片段的 replaceRaw 语义分离。 */
    static NodeEdit removeNode(const QString& source, const AstNode* node);

    /** 修改节点属性；环境改名会同时改 \begin 与 \end（返回两条指令）。 */
    static QVector<NodeEdit> setProperty(const QString& source, const AstNode* node,
                                         const QString& name, const QVariant& value);

    /** 在节点结束位置之后插入 LaTeX 片段（用于插入同级节点）。 */
    static NodeEdit insertAfter(const QString& source, const AstNode* node,
                                const QString& snippet, const QString& label = QStringLiteral("visual-insert"));

    /** 合并多条不重叠指令为一次源码替换，保证单步可撤销。 */
    static QString applyEdits(const QString& source, const QVector<NodeEdit>& edits,
                              int* firstCursor = nullptr);

    static QString describeNode(const AstNode* node);

    static QStringList headingCommands();
    static QStringList emphasisCommands();
    static QStringList environmentNames();
    static QString commandForLevel(int level);
    static int levelForCommand(const QString& cmd);
};

} // namespace paper
