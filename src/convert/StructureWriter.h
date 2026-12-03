#pragma once

#include "StructureTree.h"

#include <QString>
#include <QStringList>

namespace paper {
namespace convert {

/**
 * StructureTree → LaTeX 的受控回写器。
 *
 * StructureTree 本身只读且不持有编辑后的文本；本类只把节点上已经编辑好的
 * editableText 按源码区间反向替换回原始 source，未编辑部分逐字节保留。
 * 不透明节点永远不参与回写。
 */
class StructureWriter {
public:
    struct Options {
        bool wrapBareBody = true;       // 没有 document 环境时补最小壳
        QString documentClass = QStringLiteral("ctexart");
        QStringList packages = { QStringLiteral("amsmath,amssymb"),
                                 QStringLiteral("graphicx"),
                                 QStringLiteral("booktabs") };
        bool includeToc = false;        // 在正文开头插入 \tableofcontents
    };

    /** 无编辑时必须逐字节返回 tree.source。 */
    static QString fromTree(const StructureTree& tree,
                            QString* error = nullptr);

    static QString fromTree(const StructureTree& tree,
                            const Options& options,
                            QString* error = nullptr);

    /** 仅生成目录命令，供模板与样式系统复用。 */
    static QString tableOfContents();

private:
    struct Edit {
        int start = -1;
        int end = -1;
        QString text;
    };

    static void collectEdits(const StructureNode* node,
                             const QString& source,
                             QVector<Edit>& edits);
};

} // namespace convert
} // namespace paper
