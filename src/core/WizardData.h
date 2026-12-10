#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

/** 命令向导的数据契约：只描述行列文本，不含样式，便于单测与复用。 */
struct WizardTable {
    QVector<QStringList> rows;
    bool firstRowIsHeader = true;

    int columnCount() const;
    int rowCount() const;
    bool isEmpty() const;
};

enum class WizardAlign { Left, Center, Right };
enum class WizardFormulaEnv { Inline, Equation, Align };

/** LaTeX 生成与表格解析的纯逻辑层：不依赖任何 UI 或第三方库。 */
namespace WizardData {

/** 转义 LaTeX 特殊字符；中文与普通字符原样保留。 */
QString escape(const QString& text);

/** 列对齐字母：l / c / r。 */
QChar alignChar(WizardAlign align);

/** 表格 -> tabular 片段。首行可按表头处理；booktabs 使用三线表命令。 */
QString table(const WizardTable& table, const QString& caption, const QString& label,
              WizardAlign align, bool booktabs, bool scaleToWidth);

/** 图片 -> figure 片段。相对路径由 UI 层算好后传入。 */
QString image(const QString& relativePath, const QString& width, const QString& caption,
              const QString& label, bool centered, bool floatPosition, bool scaleToLineWidth);

/** 公式 -> 按环境包裹的 LaTeX。inline 用 $...$，equation/align 用环境。 */
QString formula(const QString& latex, WizardFormulaEnv env);

/** 引用键列表 -> \cite{...}。空键被忽略。 */
QString citation(const QStringList& keys);

/** 按分隔符解析文本矩阵；支持双引号包裹与 "" 转义。 */
WizardTable parseDelimited(const QString& text, QChar separator);

/** 从单元格矩阵构造表格，自动补齐不足的行宽。 */
WizardTable makeTable(const QVector<QStringList>& rows, bool firstRowIsHeader);

} // namespace WizardData
} // namespace paper
