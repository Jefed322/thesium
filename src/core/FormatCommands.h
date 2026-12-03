#pragma once

#include <QPair>
#include <QString>

namespace paper {

enum class Tri { Off, On, Mixed };

/** 一次格式回写的结果；newSource 是完整的新源码，交给 DocumentModel::replaceAll 单步撤销。 */
struct FormatResult {
    bool ok = false;
    bool changed = false;
    QString error;
    QString newSource;
    int cursorAfter = -1;      // 源码坐标
    int selectionAfter = 0;    // >0 表示回写后仍选中的源码长度
    QString label = QStringLiteral("format");
};

/**
 * 富文本格式 → LaTeX 源码区间替换（纯函数，无 Widgets 依赖）。
 * 所有函数只负责生成 newSource；调用方负责 apply + 重渲染。
 */
class FormatCommands {
public:
    /** 选区/光标处的行内格式状态，用于工具栏回显与"再点一次取消"。 */
    static Tri inlineState(const QString& source, int pos, int len, const QString& cmd);

    static FormatResult toggleInline(const QString& source, int pos, int len,
                                     const QString& cmd);
    static FormatResult setHeading(const QString& source, int pos, int len, int level); // 0=正文
    static FormatResult setSize(const QString& source, int pos, int len, int pt);
    static FormatResult setColor(const QString& source, int pos, int len,
                                 const QString& hexRgb); // "RRGGBB"
    static FormatResult setAlignment(const QString& source, int pos, int len,
                                     const QString& env); // center / flushleft / flushright / justify
    /** 幂等对齐：再次点击同一环境会脱掉外壳。 */
    static FormatResult toggleAlignment(const QString& source, int pos, int len,
                                        const QString& env);
    static FormatResult wrapList(const QString& source, int pos, int len, bool numbered);
    /** 幂等列表：已在同类列表中则脱壳并去掉 \item。 */
    static FormatResult toggleList(const QString& source, int pos, int len, bool numbered);
    /** 文档级排版：幂等写导言区，不改正文字符。 */
    static FormatResult setLineSpacing(const QString& source, double factor);
    static FormatResult setParagraphSpacing(const QString& source, double pt);
    static FormatResult insertObject(const QString& source, int pos, const QString& snippet);

    /** 所在段落的 [start, end)，end 指向换行符之前。 */
    static QPair<int, int> paragraphRange(const QString& source, int pos);
    /** 未转义的 } 转为 \}；不破坏已有 \}。 */
    static QString escapeBraces(const QString& text);
    /** 返回与 openPos 处 { 匹配的 } 下标；失败返回 -1。 */
    static int matchBrace(const QString& source, int openPos);

private:
    static FormatResult wrapRange(const QString& source, int pos, int len,
                                  const QString& prefix, const QString& suffix,
                                  const QString& label);
};

} // namespace paper
