#pragma once

#include <QString>
#include <QVector>

namespace paper {

struct FindReplaceOptions {
    bool useRegex = false;
    bool caseSensitive = false;
    bool wholeWord = false;
};

struct FindMatch {
    int start = 0;
    int end = 0; // 右开区间
};

/** 查找替换的纯逻辑层：供源码编辑器与查找栏共用，保持 UTF-16 offset 语义。 */
class FindReplaceHelper {
public:
    static QVector<FindMatch> findAll(const QString& text, const QString& pattern,
                                      const FindReplaceOptions& options = {});
    static QString replaceAll(const QString& text, const QString& pattern,
                              const QString& replacement,
                              const FindReplaceOptions& options = {});
};

} // namespace paper
