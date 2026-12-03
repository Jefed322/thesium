#pragma once

#include <QString>
#include <QVector>
#include <QMetaType>

namespace paper {

enum class MathNodeType {
    Fraction,
    Sqrt,
    Subscript,
    Superscript,
    Matrix,
    Fence,
    Accent,
    Text,
    Token
};

QString mathNodeTypeName(MathNodeType t);

/** 公式节点：children 为有序子节点；sourceRange 为原 latex 中的 [start, end)。 */
struct MathNode {
    MathNodeType type = MathNodeType::Token;
    QString value;
    QVector<MathNode> children;
    int sourceRange[2] = {0, 0};
    QString leftDelim;   // Fence: \\left 后的定界符
    QString rightDelim;  // Fence: \\right 后的定界符
};

/** 公式 AST：递归下降解析与自洽序列化。未知命令作为 Token 原样保留。 */
class MathAst {
public:
    static MathNode parse(const QString& latex);
    static QString toLatex(const MathNode& node);
};

MathNode parse(const QString& latex);
QString toLatex(const MathNode& node);

} // namespace paper

Q_DECLARE_METATYPE(paper::MathNodeType)
Q_DECLARE_METATYPE(paper::MathNode)
