#pragma once

#include <QString>
#include <QVector>

namespace paper {

struct CompletionItem {
    QString insertion;
    QString display;
    QString kind; // command | environment | cite | label
};

/** 基于 IncrementalParser/AST 与当前光标上下文的 LaTeX 补全候选生成器。 */
class LatexCompleter {
public:
    static QVector<CompletionItem> suggest(const QString& source, int pos);
    static QStringList commandNames();
};

} // namespace paper
