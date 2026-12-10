#pragma once

#include "BibEntry.h"
#include "CitationFormatter.h"
#include "LocalLibrary.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <utility>

namespace PaperStudio::Bib {

struct CiteOccurrence {
    QString command;
    QStringList keys;
    int start = 0;
    int end = 0;
    QString display() const;
};

struct HealthReport {
    QList<CiteOccurrence> occurrences;
    QMap<QString, QList<int>> missing;   // key -> 行号列表（1-based）
    QStringList emptyCitations;          // \cite{} 等没有 key 的空引用
    QStringList unreferenced;
    bool ok() const { return missing.isEmpty() && emptyCitations.isEmpty(); }
};

namespace CitationService {

QList<CiteOccurrence> scanCitations(const QString& source);
/** 光标所在 cite 片段；不存在返回 nullptr。 */
CiteOccurrence citationAt(const QString& source, int offset, bool* found = nullptr);
HealthReport checkHealth(const QString& source, const LocalLibrary& library);
/**
 * 若 offset 落在 \begin{document} 之前的导言区，返回正文中的安全插入位置，
 * 否则原样返回 offset。adjusted 指示是否发生了调整；找不到 document 环境
 * 或被注释掉的 \begin{document} 时不做调整。
 */
int preambleSafeOffset(const QString& source, int offset, bool* adjusted = nullptr);
/** 返回 {新源码, 新光标位置}；movedFromPreamble 指示引用是否被移出导言区。 */
QPair<QString, int> insertCitation(const QString& source, int offset,
                                   const QStringList& keys, const QString& command = QStringLiteral("cite"),
                                   bool* movedFromPreamble = nullptr);
QString formatLabel(const QList<BibEntry>& entries);

/**
 * 按引用格式计算全文引用显示标签。
 * 返回 Hash：键为逗号连接的 cite key 组，值为 [1,2] 或 (作者, 年份) 等呈现文本。
 */
QHash<QString, QString> citationLabels(const QString& source,
                                       const LocalLibrary& library,
                                       const QString& styleId);
/** 给定样式应使用的 LaTeX 引用命令：数字制 cite，著者-出版年制 citep。 */
QString citationCommandForStyle(const QString& styleId);

// ---------------- 引用编辑与参考文献列表 ----------------

/**
 * 编辑一处已存在的引用：增删 key。
 * removeKeys 优先于 addKeys；去重后若结果为空，整条 \cite{...} 被移除。
 * 返回 {新源码, 新光标位置}；occurrence 不匹配当前源码时原样返回。
 */
QPair<QString, int> updateCitation(const QString& source, const CiteOccurrence& occurrence,
                                   const QStringList& addKeys,
                                   const QStringList& removeKeys = {});

/** 从全文所有引用中移除指定 key；返回新源码与被改动的引用处数。 */
QPair<QString, int> removeKeyFromCitations(const QString& source, const QString& key);

/** 全文重命名引用键（配合 LocalLibrary::renameKey 使用）。返回 {新源码, 改动处数}。 */
QPair<QString, int> renameKeyInCitations(const QString& source,
                                         const QString& oldKey, const QString& newKey);

struct CitedBibliography {
    /** 按正文首次出现顺序排列、且在库中存在的条目。 */
    QList<BibEntry> entries;
    /** 正文引用了但库里没有的 key（保持首次出现顺序）。 */
    QStringList missingKeys;
    /** 库里有但正文没引用的 key（升序）。 */
    QStringList uncitedKeys;
};

/** 按正文引用顺序收集参考文献，供格式化预览与 .bbl 预渲染使用。 */
CitedBibliography collectCited(const QString& source, const LocalLibrary& library);

struct BibliographyPreview {
    QString text;                 // 纯文本参考文献列表
    QStringList missingKeys;      // 断链 key
    int entryCount = 0;
    bool ok() const { return missingKeys.isEmpty(); }
};

/**
 * 生成「按引用顺序编号」的参考文献列表预览。
 * styleId 决定每条的排版；options 透传给 CitationFormatter（GB/T 细节）。
 */
BibliographyPreview bibliographyPreview(const QString& source, const LocalLibrary& library,
                                        const QString& styleId,
                                        const FormatOptions& options = FormatOptions());

} // namespace CitationService
} // namespace PaperStudio::Bib
