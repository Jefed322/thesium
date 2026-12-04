#pragma once

#include <QList>
#include <QString>

namespace paper {

struct Snippet {
    QString trigger;
    QString expansion;
    int cursorOffset = -1; // 相对展开文本，光标落点；-1 表示末尾
};

/** TeXstudio 风格代码片段：缩写展开并把光标放到参数位置。 */
class SnippetManager {
public:
    SnippetManager();

    static QList<Snippet> defaults();
    QList<Snippet> snippets() const { return m_snippets; }
    void setSnippets(const QList<Snippet>& snippets) { m_snippets = snippets; }

    bool expand(const QString& typedPrefix, QString* expansion, int* cursorOffset) const;

    bool load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) const;

private:
    QList<Snippet> m_snippets;
};

} // namespace paper
