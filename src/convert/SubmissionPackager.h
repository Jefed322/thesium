#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace paper {

struct SubmissionIssue {
    QString severity;   // error | warning | info
    QString file;
    int line = 0;
    QString message;

    bool blocking() const { return severity == QStringLiteral("error"); }
};

struct SubmissionOptions {
    bool anonymize = false;
    QString journal;
    QString coverLetterText;   // 空则生成模板
    QString notes;
};

struct SubmissionResult {
    bool ok = false;
    QString packagePath;
    QString stagingDir;
    QString error;
    QVector<SubmissionIssue> issues;
    int fileCount = 0;
    qint64 bytes = 0;

    bool hasBlockingIssues() const {
        for (const SubmissionIssue& issue : issues) {
            if (issue.blocking()) return true;
        }
        return false;
    }
};

/**
 * v5.8 投稿包：把 .tex/.bib/图片/PDF/编译日志打成可提交 ZIP。
 * - 打包前做引用、图片、\input/\include、.bib 预检；
 * - 支持双盲匿名：改写主文件作者/单位/邮箱，并附匿名说明；
 * - ZIP 采用 store 模式自实现，跨平台无外部 zip 依赖。
 */
class SubmissionPackager {
public:
    static QVector<SubmissionIssue> inspect(const QString& projectRoot,
                                            const QString& mainTexPath,
                                            const QString& sourceText,
                                            const QStringList& knownCitationKeys);

    static SubmissionResult build(const QString& mainTexPath,
                                  const QString& projectRoot,
                                  const QString& outZip,
                                  const QString& sourceText,
                                  const SubmissionOptions& options,
                                  const QStringList& knownCitationKeys,
                                  const QString& compiledPdf = {},
                                  const QString& compileLog = {});

    static QString anonymizeSource(const QString& source);
};

}  // namespace paper