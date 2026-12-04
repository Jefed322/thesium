#include "UnicodeMathNormalizer.h"

#include "CompileSymbolMap.h"

namespace paper {

UnicodeMathNormalizer::Result UnicodeMathNormalizer::normalize(const QString& source) {
    Result result;
    result.text.reserve(source.size() + 64);
    bool inMath = false;
    bool escaped = false;
    bool inComment = false;

    for (int i = 0; i < source.size(); ++i) {
        const QChar c = source.at(i);

        if (c == QLatin1Char('\n')) {
            inComment = false;
            escaped = false;
            result.text.append(c);
            continue;
        }
        if (inComment) {
            result.text.append(c);
            continue;
        }
        if (c == QLatin1Char('%')) {
            inComment = true;
            result.text.append(c);
            continue;
        }
        if (escaped) {
            escaped = false;
            result.text.append(c);
            continue;
        }
        if (c == QLatin1Char('\\')) {
            escaped = true;
            result.text.append(c);
            continue;
        }
        if (c == QLatin1Char('$')) {
            inMath = !inMath;
            result.text.append(c);
            continue;
        }

        const ushort code = c.unicode();
        if (code >= 0x80) {
            const QString hex = QString::number(code, 16).toUpper().rightJustified(4, QLatin1Char('0'));
            const SymbolFix fix = CompileSymbolMap::fix(hex);
            if (fix.valid()) {
                ++result.replacements;
                result.symbols.append(hex);
                if (fix.removable) continue;
                if (inMath) result.text.append(fix.latex);
                else result.text.append(QStringLiteral("$") + fix.latex + QStringLiteral("$"));
                continue;
            }
        }
        result.text.append(c);
    }
    return result;
}

} // namespace paper
