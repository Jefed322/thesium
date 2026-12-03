#pragma once

#include <QObject>
#include <QString>

class QTextBlockFormat;
class QTextCharFormat;

namespace paper {

class BiProjectionController;
class CommandStack;
class DocumentModel;

/**
 * 用户动作分发器：把"插入/格式/删除"翻译成一次源码编辑。
 *
 * 所有写入都经由 DocumentModel::applyEdit（或视图坐标入口的 applyViewEdit）；
 * 若外部传入的 CommandStack 不是模型自带的 commands()，则先以 record=false
 * 写入模型，再向外部栈 push 一次，保证每个用户动作恰好一条撤销记录。
 */
class EditorCommands : public QObject {
    Q_OBJECT

public:
    explicit EditorCommands(DocumentModel* model, CommandStack* stack,
                            QObject* parent = nullptr);
    explicit EditorCommands(BiProjectionController* controller,
                            CommandStack* stack, QObject* parent = nullptr);
    EditorCommands(BiProjectionController* controller, DocumentModel* model,
                   CommandStack* stack, QObject* parent = nullptr);

    void setModel(DocumentModel* model) { m_model = model; }
    void setController(BiProjectionController* controller) { m_controller = controller; }
    DocumentModel* model() const { return m_model; }
    CommandStack* stack() const { return m_stack; }

    // 下列 pos/len 均为 canonical 源码字符坐标；pos < 0 表示正文末尾（\\end{document} 之前）。
    bool insertImage(const QString& path, int pos = -1);
    bool insertTable(int rows, int cols, int pos = -1);
    bool insertFormula(const QString& latex, int pos = -1, bool display = true);
    bool insertSymbol(const QString& symbol, int pos = -1);
    bool insertPageBreak(int pos = -1);
    bool insertBlankPage(int pos = -1);
    bool insertToc(int pos = -1);
    bool setHeading(int level, int pos, int len);
    bool setParagraphFormat(const QTextBlockFormat& format, int pos, int len);
    bool deleteAt(int pos, int len);
    bool formatSelection(const QTextCharFormat& charFormat,
                         const QTextBlockFormat& blockFormat, int pos, int len);

    // 视图坐标入口：走 DocumentModel::applyViewEdit（外部栈时先映射回源码）。
    bool insertSnippetAtView(int viewPos, const QString& snippet);
    bool deleteAtView(int viewPos, int viewLen);

Q_SIGNALS:
    void commandExecuted(const QString& command);

private:
    int resolvePos(int pos) const;
    bool applySourceChange(int pos, int removed, const QString& inserted,
                           const QString& label);
    bool applyViewChange(int viewPos, int removed, const QString& inserted,
                         const QString& label);
    bool applyWholeSource(const QString& newSource, const QString& label);

    DocumentModel* m_model = nullptr;
    BiProjectionController* m_controller = nullptr;
    CommandStack* m_stack = nullptr;
};

} // namespace paper
