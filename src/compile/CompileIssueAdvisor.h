#pragma once

#include "CompileService.h"

#include <QString>
#include <QStringList>

namespace paper {

/**
 * 把编译器原文提示翻译成普通用户能看懂的中文，并给出可操作的解决建议。
 * 该类只依赖 QtCore，便于在 GUI 与单元测试中复用。
 */
struct IssueAdvice {
    QString title;          // 中文短标题
    QString translation;    // 中文翻译/解释
    QString reason;         // 可能原因（面向普通用户）
    QStringList steps;      // 解决步骤
    QString replacement;    // 可直接复制的 LaTeX 替换文本（可为空）
    QString replacementLabel; // 替换文本说明
};

class CompileIssueAdvisor {
public:
    static IssueAdvice advise(const CompileError& error);
    static QString translate(const CompileError& error);
};

} // namespace paper
