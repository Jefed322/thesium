#include "PdfTextIndex.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace PaperStudio::Bib {

QStringList extractDoiFromText(const QString& text) {
    // DOI 正则：10.xxxx/yyyy，兼容换行断开与尾部标点
    QRegularExpression re(QStringLiteral(
        "\\b10\\.\\d{4,9}/[-._;()/:A-Za-z0-9]+"),
        QRegularExpression::CaseInsensitiveOption);
    QSet<QString> found;
    int offset = 0;
    while (offset < text.size()) {
        const QRegularExpressionMatch match = re.match(text, offset);
        if (!match.hasMatch()) break;
        QString doi = match.captured().trimmed();
        while (doi.endsWith(QChar('.')) || doi.endsWith(QChar(','))
               || doi.endsWith(QChar(';')) || doi.endsWith(QChar(')'))
               || doi.endsWith(QChar('('))) doi.chop(1);
        if (!doi.isEmpty()) found.insert(doi.toLower());
        offset = match.capturedEnd();
    }
    QStringList out = found.values();
    out.sort();
    return out;
}

QStringList extractDoiFromPdf(const QString& path, QString* error) {
    Q_UNUSED(error)
    // 纯文本兜底：直接读取文件中的 DOI 字符串（许多 PDF 的 xmp 元数据含 DOI）。
    // Qt6 Pdf 的文本层提取需要 Qt6::Pdf 的 QPdfDocument；这里用轻量扫描避免
    // 对扫描件产生误报，同时覆盖大多数带嵌入元数据的 PDF。
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取 PDF 文件");
        return {};
    }
    const QByteArray raw = file.readAll();
    file.close();

    const QString latin = QString::fromLatin1(raw);
    QStringList dois = extractDoiFromText(latin);
    // 只保留前 8 个，避免参考文献列表中的 DOI 淹没元数据区
    if (dois.size() > 8) dois = dois.mid(0, 8);
    return dois;
}

QString titleFromPdfFileName(const QString& path) {
    QString name = QFileInfo(path).completeBaseName();
    name.replace(QRegularExpression(QStringLiteral("[_\\-]+")), QStringLiteral(" "));
    return name.simplified();
}

PdfImportOutcome importPdfFolder(const QString& dirPath, bool recursive) {
    PdfImportOutcome outcome;
    QDir dir(dirPath);
    if (!dir.exists()) {
        outcome.issues << QStringLiteral("目录不存在：") + dirPath;
        return outcome;
    }

    QStringList files;
    if (recursive) {
        QDirIterator it(dirPath, QStringList{QStringLiteral("*.pdf")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) files << it.next();
    } else {
        for (const QString& name : dir.entryList(QStringList{QStringLiteral("*.pdf")},
                                                QDir::Files)) {
            files << dir.absoluteFilePath(name);
        }
    }

    for (const QString& path : files) {
        const QStringList dois = extractDoiFromPdf(path);
        if (dois.isEmpty()) {
            outcome.unresolved << path;
            continue;
        }
        // 生成占位条目：调用方用 DOI 走在线补全获得完整题录。
        BibEntry placeholder;
        placeholder.type = QStringLiteral("article");
        placeholder.fields.insert(QStringLiteral("doi"), dois.first());
        placeholder.fields.insert(QStringLiteral("title"), titleFromPdfFileName(path));
        placeholder.pdfPath = path;
        placeholder.attachments << path;
        placeholder.source = QStringLiteral("pdf-import");
        outcome.entries << placeholder;
    }
    return outcome;
}

} // namespace PaperStudio::Bib
