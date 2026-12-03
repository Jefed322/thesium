#pragma once

#include "CslEngine.h"

#include <QString>
#include <QStringList>

namespace PaperStudio::Bib::csl {

/** 把 CSL 渲染结果转换成可直接插入 LaTeX 的 thebibliography 片段。 */
class CslBblGenerator {
public:
    struct Options {
        QString width;
        bool escapeSpecialChars;

        Options() : width(QStringLiteral("99")), escapeSpecialChars(true) {}
    };

    static QString generate(const CslRenderResult& result,
                            const QStringList& keys = QStringList(),
                            const Options& options = Options());
    static QString generate(const QStringList& keys,
                            const QStringList& entries,
                            const Options& options = Options());

    static QString escapeLatex(const QString& text);
    static QStringList sanitizeKeys(const QStringList& keys);
    static QStringList splitEntries(const QString& bibliographyText, int expected = 0);
};

} // namespace PaperStudio::Bib::csl
