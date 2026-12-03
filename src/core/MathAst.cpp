#include "MathAst.h"

namespace paper {
namespace {

/** 返回与 open 匹配的 close 之后的位置；转义字符整体跳过。 */
int readBalanced(const QString& s, int i, QChar open, QChar close) {
    if (i < 0 || i >= s.size() || s.at(i) != open) return -1;
    int depth = 0;
    for (int p = i; p < s.size(); ++p) {
        const QChar ch = s.at(p);
        if (ch == QLatin1Char('\\')) { ++p; continue; }
        if (ch == open) ++depth;
        else if (ch == close) {
            if (--depth == 0) return p + 1;
        }
    }
    return -1;
}

struct StopFlags {
    bool brace = false;
    bool matrixEnd = false;
    bool right = false;
};

class MathParser {
public:
    explicit MathParser(const QString& s) : m_s(s) {}

    MathNode parseAll() {
        MathNode root;
        root.type = MathNodeType::Text;
        root.sourceRange[0] = 0;
        root.children = parseSequence(StopFlags());
        root.sourceRange[1] = m_i;
        // 顶层只有一个结构化数学对象时直接返回该对象，便于结构化编辑器
        // 读取分数/根式/矩阵/围栏的参数；其它情况保留 Text 包装。
        if (root.children.size() == 1) {
            const MathNode& only = root.children.at(0);
            if (only.type == MathNodeType::Fraction || only.type == MathNodeType::Sqrt
                || only.type == MathNodeType::Matrix || only.type == MathNodeType::Fence) {
                return only;
            }
        }
        return root;
    }

private:
    const QString& m_s;
    int m_i = 0;

    bool atEnd(const QString& token) const {
        return m_s.size() - m_i >= token.size()
            && m_s.mid(m_i, token.size()) == token;
    }

    bool shouldStop(const StopFlags& f) const {
        if (m_i >= m_s.size()) return true;
        if (f.brace && m_s.at(m_i) == QLatin1Char('}')) return true;
        if (f.matrixEnd && atEnd(QStringLiteral("\\end{"))) return true;
        if (f.right && atEnd(QStringLiteral("\\right"))) return true;
        return false;
    }

    QVector<MathNode> parseSequence(const StopFlags& f) {
        QVector<MathNode> out;
        while (!shouldStop(f)) {
            MathNode atom = parseAtom();
            // 上下标可以连续叠加：x_i^2
            while (m_i < m_s.size()
                   && (m_s.at(m_i) == QLatin1Char('^')
                       || m_s.at(m_i) == QLatin1Char('_'))) {
                const QChar op = m_s.at(m_i++);
                MathNode script = parseScriptArgument();
                MathNode node;
                node.type = (op == QLatin1Char('^')) ? MathNodeType::Superscript
                                                     : MathNodeType::Subscript;
                node.children.append(atom);
                node.children.append(script);
                node.sourceRange[0] = atom.sourceRange[0];
                node.sourceRange[1] = script.sourceRange[1];
                atom = node;
            }
            out.append(atom);
        }
        return out;
    }

    MathNode parseScriptArgument() {
        if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('{')) return readGroupNode();
        if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('\\')) return parseCommand();
        MathNode node;
        node.type = MathNodeType::Token;
        node.sourceRange[0] = m_i;
        node.value = m_s.at(m_i);
        ++m_i;
        node.sourceRange[1] = m_i;
        return node;
    }

    /** 读取一个完整 {...} 组，整体作为 Text 节点保存，保证逐字节往返。 */
    MathNode readGroupNode() {
        MathNode node;
        node.type = MathNodeType::Text;
        node.sourceRange[0] = m_i;
        const int end = readBalanced(m_s, m_i, QLatin1Char('{'), QLatin1Char('}'));
        if (end < 0) {
            node.value = m_s.at(m_i);
            ++m_i;
        } else {
            node.value = m_s.mid(m_i, end - m_i);
            m_i = end;
        }
        node.sourceRange[1] = m_i;
        return node;
    }

    /** 读取 \\begin{name} 中的 name，并把 m_i 移到右花括号之后。 */
    QString readEnvName(int* after) {
        int i = m_i;
        if (i < m_s.size() && m_s.at(i) == QLatin1Char('\\')) ++i;
        while (i < m_s.size() && m_s.at(i).isLetter()) ++i;
        while (i < m_s.size() && m_s.at(i).isSpace()) ++i;
        *after = i;
        if (i >= m_s.size() || m_s.at(i) != QLatin1Char('{')) return QString();
        const int j = readBalanced(m_s, i, QLatin1Char('{'), QLatin1Char('}'));
        if (j < 0) return QString();
        *after = j;
        return m_s.mid(i + 1, j - i - 2);
    }

    /** 读取 \\left / \\right 后的定界符（单字符或反斜杠命令）。 */
    QString readDelimiter() {
        if (m_i >= m_s.size()) return QString();
        if (m_s.at(m_i) == QLatin1Char('\\')) {
            const int start = m_i++;
            while (m_i < m_s.size() && m_s.at(m_i).isLetter()) ++m_i;
            return m_s.mid(start, m_i - start);
        }
        return QString(m_s.at(m_i++));
    }

    MathNode parseCommand() {
        const int start = m_i;
        ++m_i; // 反斜杠
        QString cmd;
        if (m_i < m_s.size() && m_s.at(m_i).isLetter()) {
            const int cs = m_i;
            while (m_i < m_s.size() && m_s.at(m_i).isLetter()) ++m_i;
            cmd = m_s.mid(cs, m_i - cs);
        } else if (m_i < m_s.size()) {
            cmd = m_s.at(m_i++);
        }
        const QString full = QStringLiteral("\\") + cmd;

        MathNode node;
        node.sourceRange[0] = start;

        if (cmd == QLatin1String("\\")) { // 行分隔符 \\
            node.type = MathNodeType::Token;
            node.value = QStringLiteral("\\\\");
        } else if (cmd == QLatin1String("frac") || cmd == QLatin1String("dfrac")
                   || cmd == QLatin1String("tfrac")) {
            node.type = MathNodeType::Fraction;
            node.value = full;
            if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('{')) {
                node.children.append(readGroupNode());
            }
            while (m_i < m_s.size() && m_s.at(m_i).isSpace()) ++m_i;
            if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('{')) {
                node.children.append(readGroupNode());
            }
        } else if (cmd == QLatin1String("sqrt")) {
            node.type = MathNodeType::Sqrt;
            node.value = full;
            if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('[')) {
                const int end = readBalanced(m_s, m_i, QLatin1Char('['), QLatin1Char(']'));
                if (end > 0) {
                    MathNode idx;
                    idx.type = MathNodeType::Text;
                    idx.sourceRange[0] = m_i;
                    idx.value = m_s.mid(m_i, end - m_i);
                    idx.sourceRange[1] = end;
                    node.children.append(idx);
                    m_i = end;
                }
            }
            while (m_i < m_s.size() && m_s.at(m_i).isSpace()) ++m_i;
            if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('{')) {
                node.children.append(readGroupNode());
            }
        } else if (cmd == QLatin1String("hat") || cmd == QLatin1String("bar")
                   || cmd == QLatin1String("vec") || cmd == QLatin1String("tilde")
                   || cmd == QLatin1String("dot") || cmd == QLatin1String("widehat")
                   || cmd == QLatin1String("overline") || cmd == QLatin1String("underline")) {
            node.type = MathNodeType::Accent;
            node.value = full;
            while (m_i < m_s.size() && m_s.at(m_i).isSpace()) ++m_i;
            if (m_i < m_s.size() && m_s.at(m_i) == QLatin1Char('{')) {
                node.children.append(readGroupNode());
            }
        } else if (cmd == QLatin1String("begin")) {
            node.type = MathNodeType::Matrix;
            int after = m_i;
            const QString name = readEnvName(&after);
            node.value = name;
            m_i = after;
            StopFlags f;
            f.matrixEnd = true;
            node.children = parseSequence(f);
            if (atEnd(QStringLiteral("\\end{"))) {
                int dummy = m_i;
                readEnvName(&dummy);
                if (dummy > m_i) m_i = dummy; // 即使名称不匹配也前移，避免死循环
            }
        } else if (cmd == QLatin1String("left")) {
            node.type = MathNodeType::Fence;
            node.value = full;
            node.leftDelim = readDelimiter();
            StopFlags f;
            f.right = true;
            node.children = parseSequence(f);
            if (atEnd(QStringLiteral("\\right"))) {
                m_i += QStringLiteral("\\right").size();
                node.rightDelim = readDelimiter();
            }
        } else {
            // 未知命令作为 Token 原样保留，连同紧随其后的 {...} / [...] 参数。
            node.type = MathNodeType::Token;
            QString val = full;
            while (m_i < m_s.size()
                   && (m_s.at(m_i) == QLatin1Char('{') || m_s.at(m_i) == QLatin1Char('['))) {
                const QChar open = m_s.at(m_i);
                const QChar close = (open == QLatin1Char('{')) ? QLatin1Char('}') : QLatin1Char(']');
                const int end = readBalanced(m_s, m_i, open, close);
                if (end < 0) break;
                val += m_s.mid(m_i, end - m_i);
                m_i = end;
            }
            node.value = val;
        }
        node.sourceRange[1] = m_i;
        return node;
    }

    MathNode parseAtom() {
        if (m_s.at(m_i) == QLatin1Char('\\')) return parseCommand();
        if (m_s.at(m_i) == QLatin1Char('{')) return readGroupNode();
        const int start = m_i;
        while (m_i < m_s.size()) {
            const QChar c = m_s.at(m_i);
            if (c == QLatin1Char('\\') || c == QLatin1Char('{') || c == QLatin1Char('}')
                || c == QLatin1Char('^') || c == QLatin1Char('_') || c == QLatin1Char('&')) {
                break;
            }
            ++m_i;
        }
        if (m_i == start) ++m_i; // & 等单字符标记
        MathNode node;
        node.type = MathNodeType::Token;
        node.sourceRange[0] = start;
        node.value = m_s.mid(start, m_i - start);
        node.sourceRange[1] = m_i;
        return node;
    }
};

} // namespace

QString mathNodeTypeName(MathNodeType t) {
    switch (t) {
        case MathNodeType::Fraction: return QStringLiteral("Fraction");
        case MathNodeType::Sqrt: return QStringLiteral("Sqrt");
        case MathNodeType::Subscript: return QStringLiteral("Subscript");
        case MathNodeType::Superscript: return QStringLiteral("Superscript");
        case MathNodeType::Matrix: return QStringLiteral("Matrix");
        case MathNodeType::Fence: return QStringLiteral("Fence");
        case MathNodeType::Accent: return QStringLiteral("Accent");
        case MathNodeType::Text: return QStringLiteral("Text");
        case MathNodeType::Token: return QStringLiteral("Token");
    }
    return QStringLiteral("Token");
}

MathNode MathAst::parse(const QString& latex) {
    return MathParser(latex).parseAll();
}

QString MathAst::toLatex(const MathNode& node) {
    switch (node.type) {
        case MathNodeType::Token:
            return node.value;
        case MathNodeType::Text:
        case MathNodeType::Fraction:
        case MathNodeType::Sqrt:
        case MathNodeType::Accent: {
            QString out = node.value;
            for (const MathNode& c : node.children) out += toLatex(c);
            return out;
        }
        case MathNodeType::Subscript:
        case MathNodeType::Superscript: {
            QString out;
            if (!node.children.isEmpty()) out += toLatex(node.children.at(0));
            out += (node.type == MathNodeType::Subscript) ? QLatin1Char('_') : QLatin1Char('^');
            if (node.children.size() > 1) out += toLatex(node.children.at(1));
            return out;
        }
        case MathNodeType::Matrix: {
            QString out = QStringLiteral("\\begin{") + node.value + QLatin1Char('}');
            for (const MathNode& c : node.children) out += toLatex(c);
            out += QStringLiteral("\\end{") + node.value + QLatin1Char('}');
            return out;
        }
        case MathNodeType::Fence: {
            QString out = QStringLiteral("\\left") + node.leftDelim;
            for (const MathNode& c : node.children) out += toLatex(c);
            out += QStringLiteral("\\right") + node.rightDelim;
            return out;
        }
    }
    return node.value;
}

MathNode parse(const QString& latex) {
    return MathAst::parse(latex);
}

QString toLatex(const MathNode& node) {
    return MathAst::toLatex(node);
}

} // namespace paper
