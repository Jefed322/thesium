#include "CompileSymbolMap.h"

#include <QHash>

namespace paper {

SymbolFix CompileSymbolMap::fix(const QString& codepoint) {
    static const QHash<QString, QString> commands = {
        {QStringLiteral("03B1"), QStringLiteral("\\alpha")},
        {QStringLiteral("03B2"), QStringLiteral("\\beta")},
        {QStringLiteral("03B3"), QStringLiteral("\\gamma")},
        {QStringLiteral("03B4"), QStringLiteral("\\delta")},
        {QStringLiteral("03B7"), QStringLiteral("\\eta")},
        {QStringLiteral("03BB"), QStringLiteral("\\lambda")},
        {QStringLiteral("03BC"), QStringLiteral("\\mu")},
        {QStringLiteral("03C0"), QStringLiteral("\\pi")},
        {QStringLiteral("03C3"), QStringLiteral("\\sigma")},
        {QStringLiteral("03C6"), QStringLiteral("\\varphi")},
        {QStringLiteral("03C9"), QStringLiteral("\\omega")},
        {QStringLiteral("2032"), QStringLiteral("^\\prime")},
        {QStringLiteral("2080"), QStringLiteral("_0")},
        {QStringLiteral("2081"), QStringLiteral("_1")},
        {QStringLiteral("2082"), QStringLiteral("_2")},
        {QStringLiteral("2083"), QStringLiteral("_3")},
        {QStringLiteral("2084"), QStringLiteral("_4")},
        {QStringLiteral("2085"), QStringLiteral("_5")},
        {QStringLiteral("2086"), QStringLiteral("_6")},
        {QStringLiteral("2087"), QStringLiteral("_7")},
        {QStringLiteral("2088"), QStringLiteral("_8")},
        {QStringLiteral("2089"), QStringLiteral("_9")},
        {QStringLiteral("2070"), QStringLiteral("^0")},
        {QStringLiteral("2074"), QStringLiteral("^4")},
        {QStringLiteral("2075"), QStringLiteral("^5")},
        {QStringLiteral("2076"), QStringLiteral("^6")},
        {QStringLiteral("2077"), QStringLiteral("^7")},
        {QStringLiteral("2078"), QStringLiteral("^8")},
        {QStringLiteral("2079"), QStringLiteral("^9")},
        {QStringLiteral("2264"), QStringLiteral("\\leq")},
        {QStringLiteral("2265"), QStringLiteral("\\geq")},
        {QStringLiteral("2260"), QStringLiteral("\\neq")},
        {QStringLiteral("2248"), QStringLiteral("\\approx")},
        {QStringLiteral("2223"), QStringLiteral("\\mid")},
        {QStringLiteral("00D7"), QStringLiteral("\\times")},
        {QStringLiteral("00F7"), QStringLiteral("\\div")},
        {QStringLiteral("00B1"), QStringLiteral("\\pm")},
        {QStringLiteral("2212"), QStringLiteral("-")},
        {QStringLiteral("00B0"), QStringLiteral("^\\circ")},
        {QStringLiteral("221E"), QStringLiteral("\\infty")},
        {QStringLiteral("2192"), QStringLiteral("\\to")},
        {QStringLiteral("2190"), QStringLiteral("\\leftarrow")}
    };

    static const QStringList invisible = {
        QStringLiteral("200B"), QStringLiteral("200C"),
        QStringLiteral("200D"), QStringLiteral("FEFF")
    };

    if (invisible.contains(codepoint)) return SymbolFix{QString(), true};
    const QString command = commands.value(codepoint);
    return SymbolFix{command, false};
}

QString CompileSymbolMap::displayReplacement(const QString& codepoint, bool* removable) {
    const SymbolFix symbol = fix(codepoint);
    if (removable) *removable = symbol.removable;
    if (!symbol.valid()) return QString();
    if (symbol.removable) return QStringLiteral("（删除该字符）");
    return QStringLiteral("$%1$").arg(symbol.latex);
}

} // namespace paper
