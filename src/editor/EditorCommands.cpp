#include "EditorCommands.h"

#include "BiProjectionController.h"
#include "CommandStack.h"
#include "DocumentModel.h"
#include "FormatCommands.h"

#include <QFont>
#include <QRegularExpression>
#include <QStringList>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextFormat>

namespace paper {

EditorCommands::EditorCommands(DocumentModel* model, CommandStack* stack,
                               QObject* parent)
    : QObject(parent), m_model(model), m_stack(stack) {}

EditorCommands::EditorCommands(BiProjectionController* controller,
                               CommandStack* stack, QObject* parent)
    : QObject(parent), m_controller(controller), m_stack(stack) {}

EditorCommands::EditorCommands(BiProjectionController* controller,
                               DocumentModel* model, CommandStack* stack,
                               QObject* parent)
    : QObject(parent), m_model(model), m_controller(controller), m_stack(stack) {}

int EditorCommands::resolvePos(int pos) const {
    if (!m_model) return 0;
    const QString& source = m_model->source();
    if (pos >= 0) return qBound(0, pos, source.size());

    static const QRegularExpression endDoc(
        QStringLiteral("\\\\end\\s*\\{\\s*document\\s*\\}"));
    const QRegularExpressionMatch match = endDoc.match(source);
    return match.hasMatch() ? match.capturedStart() : source.size();
}

bool EditorCommands::applySourceChange(int pos, int removed,
                                       const QString& inserted,
                                       const QString& label) {
    if (!m_model) return false;

    const QString before = m_model->source();
    pos = qBound(0, pos, before.size());
    removed = qBound(0, removed, before.size() - pos);

    // 未显式传入命令栈时使用模型自带栈；外部栈时由我们 push 一次，
    // 保证每个用户动作在撤销栈中恰好产生一条记录。
    const bool recordInModel = (!m_stack || m_stack == &m_model->commands());
    m_model->applyEdit(pos, removed, inserted, label, recordInModel);

    if (!recordInModel && m_stack) {
        m_stack->push(before, m_model->source(), pos, label);
    }
    Q_EMIT commandExecuted(label);
    return true;
}

bool EditorCommands::applyViewChange(int viewPos, int removed,
                                     const QString& inserted,
                                     const QString& label) {
    if (!m_model) return false;

    const bool recordedByModel = (!m_stack || m_stack == &m_model->commands());
    if (recordedByModel) {
        const bool ok = m_model->applyViewEdit(viewPos, removed, inserted);
        if (ok) Q_EMIT commandExecuted(label);
        return ok;
    }

    // 外部栈：视图区间先映射成源码区间，再走统一的单步写入口。
    int srcPos = m_controller ? m_controller->viewToSource(viewPos)
                              : m_model->sourceMap().viewCursorToSource(viewPos);
    srcPos = qBound(0, srcPos, m_model->source().size());
    int srcRemoved = 0;
    if (removed > 0) {
        const Projection& p = m_model->project();
        const int lastView = qMin(viewPos + removed - 1, p.viewToSource.size() - 1);
        if (lastView >= 0) {
            const int lastSrc = p.viewToSource.value(lastView, srcPos);
            srcRemoved = qBound(0, lastSrc - srcPos + 1,
                                m_model->source().size() - srcPos);
        }
    }
    return applySourceChange(srcPos, srcRemoved, inserted, label);
}

bool EditorCommands::applyWholeSource(const QString& newSource,
                                      const QString& label) {
    if (!m_model) return false;
    return applySourceChange(0, m_model->source().size(), newSource, label);
}

bool EditorCommands::insertImage(const QString& path, int pos) {
    if (path.trimmed().isEmpty()) return false;
    const QString snippet =
        QStringLiteral("\\begin{figure}[htbp]\n\\centering\n"
                       "\\includegraphics[width=0.8\\linewidth]{%1}\n"
                       "\\caption{}\n\\end{figure}\n")
            .arg(path.trimmed());
    return applySourceChange(resolvePos(pos), 0, snippet,
                             QStringLiteral("insert-image"));
}

bool EditorCommands::insertTable(int rows, int cols, int pos) {
    rows = qBound(1, rows, 100);
    cols = qBound(1, cols, 20);

    QString colSpec;
    for (int c = 0; c < cols; ++c) colSpec += QStringLiteral("c|");

    QString body = QStringLiteral("\\begin{tabular}{|%1}\n").arg(colSpec);
    for (int r = 0; r < rows; ++r) {
        QStringList cells;
        for (int c = 0; c < cols; ++c) cells << QString();
        body += QStringLiteral("\\hline\n") + cells.join(QStringLiteral(" & ")) +
                QStringLiteral(" \\\\\n");
    }
    body += QStringLiteral("\\hline\n\\end{tabular}\n");

    return applySourceChange(resolvePos(pos), 0, body,
                             QStringLiteral("insert-table"));
}

bool EditorCommands::insertFormula(const QString& latex, int pos, bool display) {
    if (latex.trimmed().isEmpty()) return false;
    const QString snippet = display
        ? QStringLiteral("\\[\n%1\n\\]\n").arg(latex.trimmed())
        : QStringLiteral("$%1$").arg(latex.trimmed());
    return applySourceChange(resolvePos(pos), 0, snippet,
                             QStringLiteral("insert-formula"));
}

bool EditorCommands::insertSymbol(const QString& symbol, int pos) {
    if (symbol.isEmpty()) return false;
    const bool asMath = symbol.startsWith(QLatin1Char('\\')) ||
                        symbol.at(0).isLetterOrNumber();
    const QString snippet = asMath && !symbol.contains(QLatin1Char('$'))
        ? QStringLiteral("$%1$").arg(symbol)
        : symbol;
    return applySourceChange(resolvePos(pos), 0, snippet,
                             QStringLiteral("insert-symbol"));
}

bool EditorCommands::insertPageBreak(int pos) {
    return applySourceChange(resolvePos(pos), 0,
                             QStringLiteral("\\newpage\n"),
                             QStringLiteral("insert-page-break"));
}

bool EditorCommands::insertBlankPage(int pos) {
    return applySourceChange(resolvePos(pos), 0,
                             QStringLiteral("\\newpage\n\\null\n\\newpage\n"),
                             QStringLiteral("insert-blank-page"));
}

bool EditorCommands::insertToc(int pos) {
    return applySourceChange(resolvePos(pos), 0,
                             QStringLiteral("\\tableofcontents\n"),
                             QStringLiteral("insert-toc"));
}

bool EditorCommands::setHeading(int level, int pos, int len) {
    if (!m_model) return false;
    const FormatResult result =
        FormatCommands::setHeading(m_model->source(), pos, len,
                                   qBound(0, level, 6));
    if (!result.ok) return false;
    return applyWholeSource(result.newSource, result.label);
}

bool EditorCommands::setParagraphFormat(const QTextBlockFormat& format,
                                        int pos, int len) {
    if (!m_model) return false;
    QString source = m_model->source();
    const auto run = [&source, pos, len](const FormatResult& result) {
        if (result.ok) source = result.newSource;
    };

    const Qt::Alignment alignment = format.alignment();
    if (alignment & Qt::AlignHCenter) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("center")));
    } else if (alignment & Qt::AlignRight) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("flushright")));
    } else if (alignment & Qt::AlignJustify) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("justify")));
    } else {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("flushleft")));
    }

    if (format.topMargin() > 0.5) {
        // QTextBlockFormat 的边距是像素，FormatCommands::setParagraphSpacing
        // 是文档级命令（写导言区），只接受 pt。
        run(FormatCommands::setParagraphSpacing(
            source, format.topMargin() * 72.0 / 96.0));
    }
    return applyWholeSource(source, QStringLiteral("paragraph-format"));
}

bool EditorCommands::deleteAt(int pos, int len) {
    return applySourceChange(pos, len, QString(), QStringLiteral("delete"));
}

bool EditorCommands::formatSelection(const QTextCharFormat& charFormat,
                                     const QTextBlockFormat& blockFormat,
                                     int pos, int len) {
    if (!m_model) return false;
    QString source = m_model->source();
    const auto run = [&source, pos, len](const FormatResult& result) {
        if (result.ok) source = result.newSource;
    };

    const auto toggleIfOff = [&source, pos, len, &run](const QString& cmd) {
        if (FormatCommands::inlineState(source, pos, len, cmd) == Tri::Off) {
            run(FormatCommands::toggleInline(source, pos, len, cmd));
        }
    };
    if (charFormat.fontWeight() >= QFont::Bold) {
        toggleIfOff(QStringLiteral("textbf"));
    }
    if (charFormat.fontItalic()) toggleIfOff(QStringLiteral("textit"));
    if (charFormat.fontUnderline()) toggleIfOff(QStringLiteral("underline"));

    if (charFormat.fontPointSize() > 0) {
        run(FormatCommands::setSize(source, pos, len,
                                    qRound(charFormat.fontPointSize())));
    }
    if (charFormat.hasProperty(QTextFormat::ForegroundBrush)) {
        const QString hex = charFormat.foreground().color().name().remove(
            QLatin1Char('#'));
        if (!hex.isEmpty()) run(FormatCommands::setColor(source, pos, len, hex));
    }

    const Qt::Alignment alignment = blockFormat.alignment();
    if (alignment & Qt::AlignHCenter) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("center")));
    } else if (alignment & Qt::AlignRight) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("flushright")));
    } else if (alignment & Qt::AlignJustify) {
        run(FormatCommands::setAlignment(source, pos, len,
                                         QStringLiteral("justify")));
    }

    return applyWholeSource(source, QStringLiteral("format-selection"));
}

bool EditorCommands::insertSnippetAtView(int viewPos, const QString& snippet) {
    if (snippet.isEmpty()) return false;
    return applyViewChange(viewPos, 0, snippet,
                           QStringLiteral("insert-snippet-view"));
}

bool EditorCommands::deleteAtView(int viewPos, int viewLen) {
    return applyViewChange(viewPos, viewLen, QString(),
                           QStringLiteral("delete-view"));
}

} // namespace paper
