#include "StructureWriter.h"

#include <QSet>
#include <QStringList>

namespace paper {
namespace convert {

QString StructureWriter::tableOfContents() {
    return QStringLiteral("\\tableofcontents\n");
}

void StructureWriter::collectEdits(const StructureNode* node,
                                   const QString& source,
                                   QVector<Edit>& edits) {
    if (!node) return;

    bool hasEditableChild = false;
    for (const StructureNodePtr& child : node->children) {
        if (!child) continue;
        if (child->textStart >= 0 && child->textEnd > child->textStart
            && !child->editableText.isEmpty()) {
            hasEditableChild = true;
        }
    }

    if (!node->opaque && !hasEditableChild
        && node->textStart >= 0 && node->textEnd > node->textStart
        && node->textEnd <= source.size()
        && source.mid(node->textStart, node->textEnd - node->textStart)
               != node->editableText) {
        Edit edit;
        edit.start = node->textStart;
        edit.end = node->textEnd;
        edit.text = node->editableText;
        edits.append(edit);
    }

    for (const StructureNodePtr& child : node->children) {
        collectEdits(child.data(), source, edits);
    }
}

QString StructureWriter::fromTree(const StructureTree& tree, QString* error) {
    return fromTree(tree, Options(), error);
}

QString StructureWriter::fromTree(const StructureTree& tree,
                                  const Options& options,
                                  QString* error) {
    if (error) error->clear();

    QString result = tree.source;
    QVector<Edit> edits;
    collectEdits(tree.root.data(), result, edits);

    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) {
        return a.start > b.start;
    });
    int lastStart = result.size() + 1;
    bool firstEdit = true;
    QSet<int> seenStarts;
    for (const Edit& edit : edits) {
        if (seenStarts.contains(edit.start)) continue;
        seenStarts.insert(edit.start);
        if (edit.start < 0 || edit.end > result.size() || edit.start >= edit.end) {
            if (error) {
                *error = QStringLiteral("结构节点编辑区间越界：%1-%2")
                    .arg(edit.start).arg(edit.end);
            }
            continue;
        }
        if (!firstEdit && edit.start < lastStart && edit.end > edit.start) {
            // 与更靠后的区间重叠：跳过外层区间，优先保留更精确的编辑。
            continue;
        }
        result.replace(edit.start, edit.end - edit.start, edit.text);
        lastStart = edit.start;
        firstEdit = false;
    }

    const QString beginDoc = QStringLiteral("\\begin{document}");
    if (!result.contains(beginDoc)) {
        if (!options.wrapBareBody) return result;
        QString preamble = QStringLiteral("\\documentclass[%1]{%2}\n")
            .arg(QStringLiteral("UTF8,a4paper"), options.documentClass);
        for (const QString& package : options.packages) {
            if (!package.isEmpty()) {
                preamble += QStringLiteral("\\usepackage{%1}\n").arg(package);
            }
        }
        preamble += beginDoc + QStringLiteral("\n");
        result = preamble + result + QStringLiteral("\n\\end{document}\n");
    }

    if (options.includeToc) {
        const int pos = result.indexOf(beginDoc);
        if (pos >= 0) {
            const int insertAt = pos + beginDoc.size();
            if (!result.mid(insertAt, 128).contains(QStringLiteral("\\tableofcontents"))) {
                result.insert(insertAt, QStringLiteral("\n") + tableOfContents());
            }
        }
    }
    return result;
}

} // namespace convert
} // namespace paper
