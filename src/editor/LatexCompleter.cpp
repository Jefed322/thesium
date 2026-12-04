#include "LatexCompleter.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace paper {

QStringList LatexCompleter::commandNames() {
    return {
        QStringLiteral("section"), QStringLiteral("subsection"), QStringLiteral("subsubsection"),
        QStringLiteral("paragraph"), QStringLiteral("textbf"), QStringLiteral("textit"),
        QStringLiteral("emph"), QStringLiteral("cite"), QStringLiteral("citep"),
        QStringLiteral("citet"), QStringLiteral("ref"), QStringLiteral("eqref"),
        QStringLiteral("label"), QStringLiteral("usepackage"), QStringLiteral("documentclass"),
        QStringLiteral("begin"), QStringLiteral("end"), QStringLiteral("includegraphics"),
        QStringLiteral("caption"), QStringLiteral("item"), QStringLiteral("frac"),
        QStringLiteral("sqrt"), QStringLiteral("text"), QStringLiteral("bibliography"),
        QStringLiteral("bibliographystyle"), QStringLiteral("href"), QStringLiteral("url"),
        QStringLiteral("left"), QStringLiteral("right"), QStringLiteral("mathcal")
    };
}

QVector<CompletionItem> LatexCompleter::suggest(const QString& source, int pos) {
    QVector<CompletionItem> out;
    const int cursor = qBound(0, pos, source.size());
    const QString prefix = source.left(cursor);

    auto collectKeys = [&](const QString& command) {
        QSet<QString> seen;
        const QRegularExpression re(QStringLiteral("\\\\%1\\s*\\{([^{}]*)\\}")
                                        .arg(QRegularExpression::escape(command)));
        auto it = re.globalMatch(source);
        while (it.hasNext()) {
            for (const QString& key : it.next().captured(1).split(QLatin1Char(','),
                                                                  Qt::SkipEmptyParts)) {
                const QString value = key.trimmed();
                if (!value.isEmpty() && !seen.contains(value)) {
                    seen.insert(value);
                    out.append({value, value, command});
                }
            }
        }
    };

    // \cite{...} / \ref{...} / \label{...} 内部：优先补全已有键
    static const QRegularExpression keyContext(
        QStringLiteral("\\\\(cite|citep|citet|ref|eqref|label)\\s*\\{([^{}]*)$"));
    const QRegularExpressionMatch keyMatch = keyContext.match(prefix);
    if (keyMatch.hasMatch()) {
        const QString command = keyMatch.captured(1);
        if (command == QStringLiteral("cite") || command == QStringLiteral("citep")
            || command == QStringLiteral("citet")) {
            collectKeys(QStringLiteral("cite"));
        } else if (command == QStringLiteral("label")) {
            collectKeys(QStringLiteral("label"));
        } else {
            collectKeys(QStringLiteral("label"));
        }
        if (!out.isEmpty()) return out;
    }

    // \begin{...} 内部：环境补全
    static const QRegularExpression beginContext(QStringLiteral("\\\\begin\\s*\\{([A-Za-z]*)$"));
    const QRegularExpressionMatch beginMatch = beginContext.match(prefix);
    if (beginMatch.hasMatch()) {
        for (const QString& env : {QStringLiteral("document"), QStringLiteral("abstract"),
                                   QStringLiteral("itemize"), QStringLiteral("enumerate"),
                                   QStringLiteral("figure"), QStringLiteral("table"),
                                   QStringLiteral("tabular"), QStringLiteral("equation"),
                                   QStringLiteral("align")}) {
            if (env.startsWith(beginMatch.captured(1), Qt::CaseInsensitive)) {
                out.append({env, env, QStringLiteral("environment")});
            }
        }
        return out;
    }

    // \command 前缀：命令补全
    static const QRegularExpression commandContext(QStringLiteral("\\\\([A-Za-z@]*)$"));
    const QRegularExpressionMatch commandMatch = commandContext.match(prefix);
    if (commandMatch.hasMatch()) {
        const QString typed = commandMatch.captured(1);
        for (const QString& name : commandNames()) {
            if (name.startsWith(typed, Qt::CaseInsensitive)) {
                out.append({name, QStringLiteral("\\%1").arg(name), QStringLiteral("command")});
            }
        }
        return out;
    }
    return out;
}

} // namespace paper
