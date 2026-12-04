#include "LiveLinter.h"

#include "CompileIssueAdvisor.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

namespace paper {

namespace {

int lineOf(const QString& source, int offset) {
    return source.left(qBound(0, offset, source.size())).count(QLatin1Char('\n')) + 1;
}

LintIssue makeIssue(const QString& source, int offset, const QString& message,
                    const QString& kind, const QString& fallbackAdvice) {
    LintIssue issue;
    issue.error.file = QStringLiteral("main.tex");
    issue.error.line = lineOf(source, offset);
    issue.error.message = message;
    issue.error.kind = kind;
    const IssueAdvice advice = CompileIssueAdvisor::advise(issue.error);
    issue.advice = advice.translation.isEmpty() ? fallbackAdvice : advice.translation;
    if (!advice.reason.isEmpty()) issue.advice += QStringLiteral("；原因：") + advice.reason;
    if (!advice.steps.isEmpty()) issue.advice += QStringLiteral("；建议：") + advice.steps.first();
    return issue;
}

} // namespace

QVector<LintIssue> LiveLinter::lint(const QString& source) {
    QVector<LintIssue> issues;
    if (source.isEmpty()) return issues;

    if (!source.contains(QStringLiteral("\\begin{document}"))) {
        issues.append(makeIssue(source, 0, QStringLiteral("Missing \\begin{document}"),
                                QStringLiteral("error"),
                                QStringLiteral("缺少 \\begin{document}，请在导言区之后添加文档开始命令。")));
    }
    if (!source.contains(QStringLiteral("\\end{document}"))) {
        issues.append(makeIssue(source, qMax(0, source.size() - 1),
                                QStringLiteral("Missing \\end{document}"),
                                QStringLiteral("error"),
                                QStringLiteral("缺少 \\end{document}，请在文末添加文档结束命令。")));
    }

    static const QRegularExpression emptyCite(QStringLiteral("\\\\cite[a-zA-Z]*\\s*\\{\\s*\\}"));
    auto citeIt = emptyCite.globalMatch(source);
    while (citeIt.hasNext()) {
        const QRegularExpressionMatch match = citeIt.next();
        issues.append(makeIssue(source, match.capturedStart(),
                                QStringLiteral("Empty citation key"), QStringLiteral("error"),
                                QStringLiteral("引用键为空，请在 \\cite{} 中填写文献键，或删除该引用。")));
    }

    // 环境配对检查（受控环境中最常见，错误可直接定位到 \begin 行）。
    static const QRegularExpression beginRe(QStringLiteral("\\\\begin\\{([A-Za-z]+)\\}"));
    static const QRegularExpression endRe(QStringLiteral("\\\\end\\{([A-Za-z]+)\\}"));
    QHash<QString, int> counts;
    QHash<QString, int> firstLine;
    auto it = beginRe.globalMatch(source);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        counts[m.captured(1)]++;
        if (!firstLine.contains(m.captured(1))) firstLine.insert(m.captured(1), lineOf(source, m.capturedStart()));
    }
    it = endRe.globalMatch(source);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        counts[m.captured(1)]--;
    }
    for (auto i = counts.constBegin(); i != counts.constEnd(); ++i) {
        if (i.value() > 0) {
            const QString env = i.key();
            const int offset = qMax(0, source.indexOf(QStringLiteral("\\begin{") + env + QStringLiteral("}")));
            issues.append(makeIssue(source, offset,
                                    QStringLiteral("Unclosed environment: ") + env,
                                    QStringLiteral("error"),
                                    QStringLiteral("环境 %1 没有对应的 \\end{%1}，请补齐结束命令。").arg(env)));
            Q_UNUSED(firstLine)
        }
    }

    // 行内 $...$ 明显不配对。
    QStringList lines = source.split(QLatin1Char('\n'));
    int offset = 0;
    for (const QString& line : lines) {
        int dollars = 0;
        for (int i = 0; i < line.size(); ++i) {
            if (line.at(i) == QLatin1Char('$') && (i == 0 || line.at(i - 1) != QLatin1Char('\\'))) ++dollars;
        }
        if (dollars % 2 == 1) {
            issues.append(makeIssue(source, offset, QStringLiteral("Unbalanced $ in math mode"),
                                    QStringLiteral("warning"),
                                    QStringLiteral("本行 $ 数量为奇数，数学公式可能未闭合，请检查是否缺少结尾 $。")));
        }
        offset += line.size() + 1;
    }

    static const QRegularExpression greek(QStringLiteral("[αβγδθλμπσφω]"));
    auto greekIt = greek.globalMatch(source);
    while (greekIt.hasNext()) {
        const QRegularExpressionMatch match = greekIt.next();
        issues.append(makeIssue(source, match.capturedStart(),
                                QStringLiteral("Unicode math character may be missing in font"),
                                QStringLiteral("warning"),
                                QStringLiteral("直接输入希腊字母可能在某些字体中缺字，建议改为 LaTeX 命令（如 α → $\\alpha$）。")));
    }
    return issues;
}

} // namespace paper
