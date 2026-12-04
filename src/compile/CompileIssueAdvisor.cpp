#include "CompileIssueAdvisor.h"

#include <QHash>
#include <QRegularExpression>

namespace paper {
namespace {

QString codepointOf(const QString& message) {
    static const QRegularExpression re(QStringLiteral("U\\+([0-9A-Fa-f]{4,6})"));
    const auto m = re.match(message);
    return m.hasMatch() ? m.captured(1).toUpper() : QString();
}

QString fontOf(const QString& message) {
    static const QRegularExpression re(QStringLiteral("\\[([^\\]]+)\\]"));
    const auto m = re.match(message);
    return m.hasMatch() ? m.captured(1) : QString();
}

QString latexForCodepoint(const QString& codepoint, bool* removable = nullptr) {
    static const QHash<QString, QString> replacements = {
        {QStringLiteral("03B1"), QStringLiteral("$\\alpha$")},
        {QStringLiteral("03B2"), QStringLiteral("$\\beta$")},
        {QStringLiteral("03B3"), QStringLiteral("$\\gamma$")},
        {QStringLiteral("03B4"), QStringLiteral("$\\delta$")},
        {QStringLiteral("03B7"), QStringLiteral("$\\eta$")},
        {QStringLiteral("03BB"), QStringLiteral("$\\lambda$")},
        {QStringLiteral("03BC"), QStringLiteral("$\\mu$")},
        {QStringLiteral("03C0"), QStringLiteral("$\\pi$")},
        {QStringLiteral("03C3"), QStringLiteral("$\\sigma$")},
        {QStringLiteral("03C6"), QStringLiteral("$\\varphi$")},
        {QStringLiteral("03C9"), QStringLiteral("$\\omega$")},
        {QStringLiteral("2032"), QStringLiteral("$^\\prime$")},
        {QStringLiteral("2080"), QStringLiteral("$_0$")},
        {QStringLiteral("2081"), QStringLiteral("$_1$")},
        {QStringLiteral("2082"), QStringLiteral("$_2$")},
        {QStringLiteral("2083"), QStringLiteral("$_3$")},
        {QStringLiteral("2084"), QStringLiteral("$_4$")},
        {QStringLiteral("2085"), QStringLiteral("$_5$")},
        {QStringLiteral("2086"), QStringLiteral("$_6$")},
        {QStringLiteral("2087"), QStringLiteral("$_7$")},
        {QStringLiteral("2088"), QStringLiteral("$_8$")},
        {QStringLiteral("2089"), QStringLiteral("$_9$")},
        {QStringLiteral("2070"), QStringLiteral("$^0$")},
        {QStringLiteral("2074"), QStringLiteral("$^4$")},
        {QStringLiteral("2075"), QStringLiteral("$^5$")},
        {QStringLiteral("2076"), QStringLiteral("$^6$")},
        {QStringLiteral("2077"), QStringLiteral("$^7$")},
        {QStringLiteral("2078"), QStringLiteral("$^8$")},
        {QStringLiteral("2079"), QStringLiteral("$^9$")},
        {QStringLiteral("2264"), QStringLiteral("$\\leq$")},
        {QStringLiteral("2265"), QStringLiteral("$\\geq$")},
        {QStringLiteral("2260"), QStringLiteral("$\\neq$")},
        {QStringLiteral("2248"), QStringLiteral("$\\approx$")},
        {QStringLiteral("2223"), QStringLiteral("$\\mid$")},
        {QStringLiteral("00D7"), QStringLiteral("$\\times$")},
        {QStringLiteral("00F7"), QStringLiteral("$\\div$")},
        {QStringLiteral("00B1"), QStringLiteral("$\\pm$")},
        {QStringLiteral("2212"), QStringLiteral("$-$")},
        {QStringLiteral("00B0"), QStringLiteral("$^\\circ$")},
        {QStringLiteral("221E"), QStringLiteral("$\\infty$")},
        {QStringLiteral("2192"), QStringLiteral("$\\to$")},
        {QStringLiteral("2190"), QStringLiteral("$\\leftarrow$")},
        {QStringLiteral("200B"), QStringLiteral("（删除该字符）")},
        {QStringLiteral("200C"), QStringLiteral("（删除该字符）")},
        {QStringLiteral("200D"), QStringLiteral("（删除该字符）")},
        {QStringLiteral("FEFF"), QStringLiteral("（删除该字符）")}
    };
    if (removable) {
        *removable = codepoint == QStringLiteral("200B") || codepoint == QStringLiteral("200C")
                  || codepoint == QStringLiteral("200D") || codepoint == QStringLiteral("FEFF");
    }
    return replacements.value(codepoint);
}

IssueAdvice genericAdvice(const CompileError& error) {
    IssueAdvice advice;
    const bool isError = error.kind != QStringLiteral("warning");
    advice.title = isError ? QStringLiteral("编译错误") : QStringLiteral("编译提示");
    advice.translation = (isError ? QStringLiteral("编译器报告错误：")
                                   : QStringLiteral("编译器提示："))
                         + error.message;
    advice.reason = QStringLiteral("这条信息来自 LaTeX 编译器，可能与宏包、字体、排版或源码中的符号有关。");
    advice.steps << QStringLiteral("点击“定位源码”，检查提示所在行及其上一行。")
                 << QStringLiteral("如果内容来自网页、Word 或 PDF，尝试重新输入该行，避免带入不可见字符。")
                 << QStringLiteral("重新编译；若提示仍存在，可复制原文在帮助文档中搜索。");
    return advice;
}

IssueAdvice missingCharacterAdvice(const CompileError& error) {
    IssueAdvice advice;
    const QString cp = codepointOf(error.message);
    const QString font = fontOf(error.message);
    bool removable = false;
    const QString replacement = latexForCodepoint(cp, &removable);
    const QString symbol = cp.isEmpty() ? QStringLiteral("该字符")
                                        : QStringLiteral("U+%1").arg(cp);

    advice.title = QStringLiteral("字体缺少字符");
    advice.translation = QStringLiteral("字体里没有「%1」这个字形，编译出的 PDF 中它可能显示为空白或方框。")
                             .arg(symbol);
    if (!font.isEmpty()) {
        advice.translation += QStringLiteral("当前字体：%1。").arg(font);
    }
    advice.reason = QStringLiteral("正文里直接输入了 Unicode 符号，但 LaTeX 使用的字体不包含它。这是论文写作中最常见的符号问题，不是软件故障。");
    if (!replacement.isEmpty()) {
        advice.steps << QStringLiteral("点击“定位源码”，找到「%1」所在位置。").arg(symbol)
                     << QStringLiteral("把该字符替换为 %1（已放在下方，可直接复制）。").arg(replacement)
                     << QStringLiteral("重新编译，符号即可正常显示。");
        advice.replacement = replacement;
        advice.replacementLabel = removable ? QStringLiteral("请从源码中删除该不可见字符")
                                            : QStringLiteral("建议替换为");
    } else {
        advice.steps << QStringLiteral("点击“定位源码”，找到「%1」所在位置。").arg(symbol)
                     << QStringLiteral("把该符号改成 LaTeX 命令，例如希腊字母写成 $\\alpha$，比较符号写成 $\\geq$。")
                     << QStringLiteral("如果不需要该符号，直接删除后重新编译。");
    }
    advice.steps << QStringLiteral("若内容是从网页粘贴的，建议改用“粘贴为纯文本”，再手动输入数学符号。");
    return advice;
}

IssueAdvice invalidCharacterAdvice(const CompileError& error) {
    IssueAdvice advice;
    const QString cp = codepointOf(error.message);
    bool removable = false;
    const QString replacement = latexForCodepoint(cp, &removable);

    advice.title = QStringLiteral("正文含无效字符");
    advice.translation = cp.isEmpty()
        ? QStringLiteral("正文中含有编译器无法识别的无效字符，通常是从网页或 PDF 复制时带入的不可见字符。")
        : QStringLiteral("正文中含有无效字符 U+%1，编译器无法识别。").arg(cp);
    advice.reason = QStringLiteral("常见原因是零宽空格、特殊控制符、全角符号或复制粘贴残留，肉眼通常看不见。");
    advice.steps << QStringLiteral("点击“定位源码”跳到该行，检查行首、行尾和符号前后。")
                 << QStringLiteral("删除可疑字符，或在该行重新输入文字。")
                 << QStringLiteral("若这是数学符号，请改用 LaTeX 命令（见下方建议）。")
                 << QStringLiteral("重新编译确认。");
    if (!replacement.isEmpty()) {
        advice.replacement = replacement;
        advice.replacementLabel = removable ? QStringLiteral("请从源码中删除该不可见字符")
                                            : QStringLiteral("建议替换为");
    }
    return advice;
}

IssueAdvice hyperrefRerunAdvice() {
    IssueAdvice advice;
    advice.title = QStringLiteral("页码标签需要重编译");
    advice.translation = QStringLiteral("hyperref 提示：需要重新编译一次才能生成正确的 PDF 页码标签。");
    advice.reason = QStringLiteral("这是 LaTeX 的正常提示。第一次编译时目录、页码或引用信息尚未稳定，不代表论文内容有问题。");
    advice.steps << QStringLiteral("直接再点击一次“编译”，多数情况下提示会消失。")
                 << QStringLiteral("如果仍有提示，可再编译一次；正文和 PDF 内容不会因此丢失。")
                 << QStringLiteral("不需要修改源码。");
    return advice;
}

IssueAdvice undefinedCommandAdvice(const CompileError& error) {
    IssueAdvice advice;
    static const QRegularExpression re(QStringLiteral("\\\\([A-Za-z@]{2,})"));
    const auto m = re.match(error.message);
    const QString command = m.hasMatch() ? m.captured(0) : QStringLiteral("某个 LaTeX 命令");

    advice.title = QStringLiteral("命令未定义");
    advice.translation = QStringLiteral("使用了未定义的 LaTeX 命令「%1」，编译器不知道该如何处理。")
                             .arg(command);
    advice.reason = QStringLiteral("常见原因是命令名拼写错误，或者忘记加载提供该命令的宏包。");
    advice.steps << QStringLiteral("点击“定位源码”，检查「%1」是否拼写正确。").arg(command)
                 << QStringLiteral("确认导言区有对应的 \\usepackage{...}；不确定时可优先使用界面按钮插入符号。")
                 << QStringLiteral("如果是数学符号，请确认它写在 $...$ 或 \\begin{equation} 环境内。");
    return advice;
}

IssueAdvice undefinedReferenceAdvice(const CompileError& error) {
    IssueAdvice advice;
    const bool citation = error.message.contains(QStringLiteral("Citation"), Qt::CaseInsensitive);
    advice.title = citation ? QStringLiteral("文献引用未定义") : QStringLiteral("交叉引用未定义");
    advice.translation = citation
        ? QStringLiteral("正文中的文献引用没有找到对应的文献条目。")
        : QStringLiteral("正文中的引用标记没有找到对应的章节、图表或公式。");
    advice.reason = citation
        ? QStringLiteral("可能是文献尚未加入文献库，或者 \\cite 中的关键词写错。")
        : QStringLiteral("通常是 \\ref / \\eqref 的标签写错，或添加了新标签后还没有重新编译。");
    advice.steps << QStringLiteral("点击“定位源码”，检查引用关键词是否拼写正确。")
                 << (citation ? QStringLiteral("在“文献”中确认该条文献已加入，且引用关键词一致。")
                              : QStringLiteral("确认目标处有对应的 \\label{...}，且标签名一致。"))
                 << QStringLiteral("重新编译 1～2 次，让引用信息刷新。");
    return advice;
}

IssueAdvice overfullAdvice(const CompileError& error) {
    IssueAdvice advice;
    static const QRegularExpression re(QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*pt"));
    const auto m = re.match(error.message);
    const QString amount = m.hasMatch() ? m.captured(1) : QStringLiteral("少量");

    advice.title = QStringLiteral("内容超出页边距");
    advice.translation = QStringLiteral("有一行内容超出了页面右侧约 %1 pt，排版会显得拥挤。").arg(amount);
    advice.reason = QStringLiteral("常见于长公式、长网址、连续英文单词或表格过宽；内容不会丢失。");
    advice.steps << QStringLiteral("点击“定位源码”，查看该行是否可以缩短或换行。")
                 << QStringLiteral("英文长单词可在合适位置加 - 或 \\-，公式可拆成多行。")
                 << QStringLiteral("表格或图片过宽时，可适当缩小宽度（例如 0.9\\linewidth）。")
                 << QStringLiteral("这是警告，不影响编译成功，可按论文排版要求决定是否调整。");
    return advice;
}

IssueAdvice fileNotFoundAdvice(const CompileError& error) {
    IssueAdvice advice;
    static const QRegularExpression re(QStringLiteral("`(.*?)'"));
    const auto m = re.match(error.message);
    const QString file = m.hasMatch() ? m.captured(1) : QStringLiteral("所需文件");

    advice.title = QStringLiteral("找不到文件");
    advice.translation = QStringLiteral("编译时需要的文件「%1」不存在或路径不正确。").arg(file);
    advice.reason = QStringLiteral("文件可能被移动、改名，或者与 main.tex 不在同一目录。");
    advice.steps << QStringLiteral("确认文件确实存在，且与 main.tex 的相对路径一致。")
                 << QStringLiteral("若图片或 .bib 文件放在子文件夹，请使用类似 figures/plot.png 的路径。")
                 << QStringLiteral("重新编译。");
    return advice;
}

IssueAdvice fontShapeAdvice() {
    IssueAdvice advice;
    advice.title = QStringLiteral("字体形状不可用");
    advice.translation = QStringLiteral("LaTeX 找不到某种字体组合（如粗体、斜体），已自动改用相近字体。");
    advice.reason = QStringLiteral("当前字体族没有对应的粗体/斜体字形，通常是字体设置问题，不影响文字内容。");
    advice.steps << QStringLiteral("若追求严格排版，可在导言区更换字体宏包或明确指定字体。")
                 << QStringLiteral("一般论文可忽略该提示，重新编译即可继续。");
    return advice;
}

} // namespace

IssueAdvice CompileIssueAdvisor::advise(const CompileError& error) {
    const QString message = error.message.trimmed();
    if (message.isEmpty()) return genericAdvice(error);

    if (message.contains(QStringLiteral("Missing character"), Qt::CaseInsensitive)) {
        return missingCharacterAdvice(error);
    }
    if (message.contains(QStringLiteral("invalid character"), Qt::CaseInsensitive)) {
        return invalidCharacterAdvice(error);
    }
    if (message.contains(QStringLiteral("Rerun to get /PageLabels"), Qt::CaseInsensitive)) {
        return hyperrefRerunAdvice();
    }
    if (message.contains(QStringLiteral("Undefined control sequence"), Qt::CaseInsensitive)) {
        return undefinedCommandAdvice(error);
    }
    if (message.contains(QStringLiteral("Citation"), Qt::CaseInsensitive)
        && message.contains(QStringLiteral("undefined"), Qt::CaseInsensitive)) {
        return undefinedReferenceAdvice(error);
    }
    if (message.contains(QStringLiteral("undefined references"), Qt::CaseInsensitive)) {
        return undefinedReferenceAdvice(error);
    }
    if (message.contains(QStringLiteral("Overfull"), Qt::CaseInsensitive)) {
        return overfullAdvice(error);
    }
    if (message.contains(QStringLiteral("not found"), Qt::CaseInsensitive)) {
        return fileNotFoundAdvice(error);
    }
    if (message.contains(QStringLiteral("Font shape"), Qt::CaseInsensitive)
        && message.contains(QStringLiteral("undefined"), Qt::CaseInsensitive)) {
        return fontShapeAdvice();
    }
    return genericAdvice(error);
}

QString CompileIssueAdvisor::translate(const CompileError& error) {
    return advise(error).translation;
}

} // namespace paper
