#include "SubmissionPackager.h"

#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

namespace paper {

namespace {

struct ZipEntry {
    QString name;
    QByteArray data;
    quint32 crc = 0;
    quint16 time = 0;
    quint16 date = 0;
    quint32 offset = 0;
};

quint32 crc32(const QByteArray& data) {
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        ready = true;
    }
    quint32 crc = 0xFFFFFFFFu;
    for (const char ch : data) {
        crc = table[(crc ^ static_cast<unsigned char>(ch)) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

void dosTimeDate(const QDateTime& stamp, quint16* time, quint16* date) {
    const QDate d = stamp.date();
    const QTime t = stamp.time();
    *time = static_cast<quint16>((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
    *date = static_cast<quint16>(((d.year() - 1980) << 9) | (d.month() << 5) | d.day());
}

class ZipWriter {
public:
    ~ZipWriter() { delete m_out; }

    bool open(const QString& path) {
        m_path = path;
        m_out = new QFile(path);
        return m_out->open(QIODevice::WriteOnly);
    }

    bool add(const QString& name, const QByteArray& data, const QDateTime& stamp) {
        if (!m_out) return false;
        ZipEntry entry;
        entry.name = name;
        entry.data = data;
        entry.crc = crc32(data);
        dosTimeDate(stamp, &entry.time, &entry.date);
        entry.offset = static_cast<quint32>(m_out->pos());

        QDataStream stream(m_out);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream << quint32(0x04034b50u);
        stream << quint16(20);
        stream << quint16(0x0800);  // UTF-8
        stream << quint16(0);       // store
        stream << entry.time << entry.date;
        stream << entry.crc;
        stream << quint32(data.size()) << quint32(data.size());
        stream << quint16(name.toUtf8().size()) << quint16(0);
        m_out->write(name.toUtf8());
        m_out->write(data);
        m_entries.append(entry);
        return stream.status() == QDataStream::Ok;
    }

    bool finish() {
        if (!m_out) return false;
        const quint32 centralStart = static_cast<quint32>(m_out->pos());
        for (const ZipEntry& entry : m_entries) {
            QDataStream stream(m_out);
            stream.setByteOrder(QDataStream::LittleEndian);
            stream << quint32(0x02014b50u);
            stream << quint16(20) << quint16(20);
            stream << quint16(0x0800) << quint16(0);
            stream << entry.time << entry.date;
            stream << entry.crc;
            stream << quint32(entry.data.size()) << quint32(entry.data.size());
            stream << quint16(entry.name.toUtf8().size()) << quint16(0) << quint16(0);
            stream << quint16(0) << quint16(0) << quint32(0);
            stream << entry.offset;
            m_out->write(entry.name.toUtf8());
        }
        const quint32 centralSize = static_cast<quint32>(m_out->pos()) - centralStart;
        QDataStream stream(m_out);
        stream.setByteOrder(QDataStream::LittleEndian);
        stream << quint32(0x06054b50u);
        stream << quint16(0) << quint16(0);
        stream << quint16(static_cast<quint16>(m_entries.size()));
        stream << quint16(static_cast<quint16>(m_entries.size()));
        stream << centralSize << centralStart;
        stream << quint16(0);
        m_out->close();
        return stream.status() == QDataStream::Ok;
    }

    void abort() {
        if (m_out) {
            m_out->close();
            QFile::remove(m_path);
        }
    }

private:
    QFile* m_out = nullptr;
    QString m_path;
    QVector<ZipEntry> m_entries;
};

QString normalized(const QString& path) {
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool underRoot(const QString& root, const QString& file) {
    const QString rel = QDir(root).relativeFilePath(normalized(file));
    return !rel.startsWith(QStringLiteral("..")) && !QDir::isAbsolutePath(rel);
}

QString readText(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(file.readAll());
}

QString resolveGraphic(const QString& root, const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return {};
    const QString absolute = QDir::isAbsolutePath(trimmed) ? trimmed : QDir(root).filePath(trimmed);
    if (QFileInfo::exists(absolute)) return normalized(absolute);
    static const QStringList extensions = {QStringLiteral(".pdf"), QStringLiteral(".png"),
                                           QStringLiteral(".jpg"), QStringLiteral(".jpeg"),
                                           QStringLiteral(".eps"), QStringLiteral(".svg"),
                                           QStringLiteral(".ps")};
    for (const QString& suffix : extensions) {
        if (QFileInfo::exists(absolute + suffix)) return normalized(absolute + suffix);
    }
    return {};
}

QString resolveTex(const QString& root, const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) return {};
    const QString absolute = QDir::isAbsolutePath(trimmed) ? trimmed : QDir(root).filePath(trimmed);
    if (QFileInfo::exists(absolute)) return normalized(absolute);
    if (!absolute.endsWith(QStringLiteral(".tex")) && QFileInfo::exists(absolute + QStringLiteral(".tex"))) {
        return normalized(absolute + QStringLiteral(".tex"));
    }
    return {};
}

QStringList citationKeys(const QString& source) {
    QStringList keys;
    const QRegularExpression re(
        QStringLiteral("\\\\(?:cite|citep|citet|parencite|textcite|autocite|footcite|nocite)"
                       "(?:\\[[^\\]]*\\])*\\{([^}]*)\\}"));
    auto it = re.globalMatch(source);
    while (it.hasNext()) {
        const QString group = it.next().captured(1);
        for (const QString& key : group.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = key.trimmed();
            if (!trimmed.isEmpty() && trimmed != QStringLiteral("*")) keys.append(trimmed);
        }
    }
    keys.removeDuplicates();
    return keys;
}

QVector<SubmissionIssue> inspectSource(const QString& root, const QString& source,
                                       const QStringList& knownKeys) {
    QVector<SubmissionIssue> issues;
    auto add = [&](const QString& severity, const QString& message, int line = 0) {
        issues.append({severity, QString(), line, message});
    };

    const QRegularExpression includeRe(QStringLiteral("\\\\(?:input|include)\\{([^}]*)\\}"));
    auto includes = includeRe.globalMatch(source);
    while (includes.hasNext()) {
        const auto match = includes.next();
        const QString raw = match.captured(1);
        if (!resolveTex(root, raw).isEmpty()) continue;
        add(QStringLiteral("error"),
            QStringLiteral("找不到 \\input/\\include 目标：%1").arg(raw),
            source.left(match.capturedStart()).count(QLatin1Char('\n')) + 1);
    }

    const QRegularExpression graphicRe(
        QStringLiteral("\\\\includegraphics(?:\\[[^\\]]*\\])?\\{([^}]*)\\}"));
    auto graphics = graphicRe.globalMatch(source);
    while (graphics.hasNext()) {
        const auto match = graphics.next();
        const QString raw = match.captured(1);
        if (!resolveGraphic(root, raw).isEmpty()) continue;
        add(QStringLiteral("error"),
            QStringLiteral("找不到图片文件：%1").arg(raw),
            source.left(match.capturedStart()).count(QLatin1Char('\n')) + 1);
    }

    const QRegularExpression bibRe(
        QStringLiteral("\\\\(?:bibliography|addbibresource)\\{([^}]*)\\}"));
    auto bibs = bibRe.globalMatch(source);
    while (bibs.hasNext()) {
        const auto match = bibs.next();
        for (QString raw : match.captured(1).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            raw = raw.trimmed();
            if (raw.isEmpty()) continue;
            const QString absolute = QDir::isAbsolutePath(raw) ? raw : QDir(root).filePath(raw);
            const QString candidate = absolute.endsWith(QStringLiteral(".bib"))
                                          ? absolute : absolute + QStringLiteral(".bib");
            if (QFileInfo::exists(absolute) || QFileInfo::exists(candidate)) continue;
            add(QStringLiteral("error"),
                QStringLiteral("找不到文献库文件：%1").arg(raw),
                source.left(match.capturedStart()).count(QLatin1Char('\n')) + 1);
        }
    }

    if (!knownKeys.isEmpty()) {
        QSet<QString> known;
        for (const QString& key : knownKeys) known.insert(key);
        for (const QString& key : citationKeys(source)) {
            if (!known.contains(key)) {
                add(QStringLiteral("warning"), QStringLiteral("引用 key 不在本地文献库：%1").arg(key));
            }
        }
    }

    if (source.contains(QStringLiteral("\\author{"))) {
        add(QStringLiteral("info"), QStringLiteral("检测到 \\author 作者信息；双盲投稿请启用匿名。"));
    }
    if (source.contains(QStringLiteral("acknowledg"), Qt::CaseInsensitive)) {
        add(QStringLiteral("info"), QStringLiteral("检测到致谢段落；双盲投稿请在导出前人工检查。"));
    }
    return issues;
}

QString submissionReadme(const SubmissionOptions& options, const QVector<SubmissionIssue>& issues,
                         int fileCount) {
    QString text;
    text += QStringLiteral("Thesium 投稿包\n");
    text += QStringLiteral("生成时间：%1\n")
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    if (!options.journal.isEmpty()) text += QStringLiteral("目标期刊：%1\n").arg(options.journal);
    text += QStringLiteral("文件数：%1\n").arg(fileCount);
    text += QStringLiteral("匿名模式：%1\n\n")
                .arg(options.anonymize ? QStringLiteral("开启") : QStringLiteral("关闭"));
    text += QStringLiteral("投稿前检查：\n");
    if (issues.isEmpty()) {
        text += QStringLiteral("- 未发现资源或引用问题。\n");
    } else {
        for (const SubmissionIssue& issue : issues) {
            text += QStringLiteral("- [%1] %2\n").arg(issue.severity, issue.message);
        }
    }
    text += QStringLiteral("\n提示：ZIP 采用 store 模式，未压缩；PDF 中的作者与元数据需在匿名模式下重新编译确认。\n");
    return text;
}

}  // namespace

QString SubmissionPackager::anonymizeSource(const QString& source) {
    QString out = source;
    out.replace(QRegularExpression(QStringLiteral("\\\\author\\s*\\{[^}]*\\}")),
                QStringLiteral("\\author{Anonymous Author(s)}"));
    out.replace(QRegularExpression(QStringLiteral("\\\\thanks\\s*\\{[^}]*\\}")), QString());
    out.replace(QRegularExpression(QStringLiteral("\\\\email\\s*\\{[^}]*\\}")),
                QStringLiteral("\\email{}"));
    out.replace(QRegularExpression(QStringLiteral("\\\\affiliation\\s*\\{[^}]*\\}")),
                QStringLiteral("\\affiliation{}"));
    out.replace(QRegularExpression(QStringLiteral("\\\\institution\\s*\\{[^}]*\\}")),
                QStringLiteral("\\institution{}"));
    out.replace(QRegularExpression(QStringLiteral("\\\\orcid\\s*\\{[^}]*\\}")),
                QStringLiteral("\\orcid{}"));
    return out;
}

QVector<SubmissionIssue> SubmissionPackager::inspect(const QString& projectRoot,
                                                     const QString& mainTexPath,
                                                     const QString& sourceText,
                                                     const QStringList& knownCitationKeys) {
    Q_UNUSED(mainTexPath);
    const QString root = normalized(projectRoot);
    QString source = sourceText;
    if (source.isEmpty() && !mainTexPath.isEmpty()) source = readText(mainTexPath);
    return inspectSource(root, source, knownCitationKeys);
}

SubmissionResult SubmissionPackager::build(const QString& mainTexPath,
                                           const QString& projectRoot,
                                           const QString& outZip,
                                           const QString& sourceText,
                                           const SubmissionOptions& options,
                                           const QStringList& knownCitationKeys,
                                           const QString& compiledPdf,
                                           const QString& compileLog) {
    SubmissionResult result;
    const QString root = normalized(projectRoot);
    if (root.isEmpty() || !QFileInfo(root).isDir()) {
        result.error = QStringLiteral("项目目录不存在");
        return result;
    }
    QString source = sourceText;
    if (source.isEmpty()) source = readText(mainTexPath);
    if (source.isEmpty()) {
        result.error = QStringLiteral("主 .tex 文件为空或无法读取");
        return result;
    }

    result.issues = inspectSource(root, source, knownCitationKeys);

    ZipWriter zip;
    if (!zip.open(outZip)) {
        result.error = QStringLiteral("无法写入 ZIP：%1").arg(outZip);
        return result;
    }

    const QString mainAbs = normalized(mainTexPath);
    const QString mainName = underRoot(root, mainAbs)
                                 ? QDir(root).relativeFilePath(mainAbs)
                                 : QFileInfo(mainAbs).fileName();
    const QByteArray finalSource =
        (options.anonymize ? anonymizeSource(source) : source).toUtf8();
    if (!zip.add(mainName, finalSource, QFileInfo(mainAbs).lastModified())) {
        zip.abort();
        result.error = QStringLiteral("写入主文件失败");
        return result;
    }

    QSet<QString> skipped;
    skipped.insert(mainAbs);
    QSet<QString> seen;
    seen.insert(mainName);

    static const QSet<QString> extensions = {
        QStringLiteral("tex"), QStringLiteral("bib"), QStringLiteral("cls"),
        QStringLiteral("sty"), QStringLiteral("bst"), QStringLiteral("bbx"),
        QStringLiteral("cbx"), QStringLiteral("def"), QStringLiteral("png"),
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("pdf"),
        QStringLiteral("eps"), QStringLiteral("svg"), QStringLiteral("csv"),
        QStringLiteral("dat")};
    static const QSet<QString> skipDirs = {
        QStringLiteral(".git"), QStringLiteral(".paperstudio"), QStringLiteral("build"),
        QStringLiteral("build-verify"), QStringLiteral("out"), QStringLiteral("collab-data"),
        QStringLiteral("archive"), QStringLiteral("node_modules"), QStringLiteral(".vs"),
        QStringLiteral(".idea"), QStringLiteral("__pycache__")};

    QDirIterator it(root, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = normalized(it.next());
        const QFileInfo info(path);
        const QString rel = QDir(root).relativeFilePath(path);
        const QString firstSegment = rel.section(QLatin1Char('/'), 0, 0);
        if (skipDirs.contains(firstSegment)) continue;
        if (rel.startsWith(QStringLiteral("."))) continue;
        if (!extensions.contains(info.suffix().toLower())) continue;
        if (info.size() > 64LL * 1024 * 1024) continue;
        if (skipped.contains(path) || seen.contains(rel)) continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QByteArray data = file.readAll();
        if (!zip.add(rel, data, info.lastModified())) {
            zip.abort();
            result.error = QStringLiteral("写入文件失败：%1").arg(rel);
            return result;
        }
        seen.insert(rel);
        ++result.fileCount;
    }

    if (!compiledPdf.isEmpty() && QFileInfo::exists(compiledPdf)) {
        QFile file(compiledPdf);
        if (file.open(QIODevice::ReadOnly)) {
            const QString name = QStringLiteral("compiled/%1").arg(QFileInfo(compiledPdf).fileName());
            if (zip.add(name, file.readAll(), QFileInfo(compiledPdf).lastModified())) {
                ++result.fileCount;
            }
        }
    }
    if (!compileLog.isEmpty()) {
        if (zip.add(QStringLiteral("logs/compile.log"), compileLog.toUtf8(),
                    QDateTime::currentDateTime())) {
            ++result.fileCount;
        }
    }

    const QString cover = options.coverLetterText.isEmpty()
        ? QStringLiteral("Dear Editor,\n\nPlease consider the enclosed manuscript for publication.\n\n"
                         "Manuscript: %1\n\nSincerely,\n%2\n")
              .arg(QFileInfo(mainTexPath).fileName(),
                   options.anonymize ? QStringLiteral("Anonymous Author(s)")
                                     : QStringLiteral("The Authors"))
        : options.coverLetterText;
    if (zip.add(QStringLiteral("cover-letter.txt"), cover.toUtf8(), QDateTime::currentDateTime())) {
        ++result.fileCount;
    }

    if (options.anonymize) {
        const QByteArray note =
            QStringLiteral("本包已启用双盲匿名：主 .tex 的作者、单位、邮箱、ORCID 已替换；"
                           "Python/LaTeX 辅助文件与 PDF 元数据请人工复核。\n").toUtf8();
        if (zip.add(QStringLiteral("ANONYMIZATION_NOTE.txt"), note, QDateTime::currentDateTime())) {
            ++result.fileCount;
        }
    }

    QJsonArray issueArray;
    for (const SubmissionIssue& issue : result.issues) {
        QJsonObject obj;
        obj.insert(QStringLiteral("severity"), issue.severity);
        obj.insert(QStringLiteral("file"), issue.file);
        obj.insert(QStringLiteral("line"), issue.line);
        obj.insert(QStringLiteral("message"), issue.message);
        issueArray.append(obj);
    }
    QJsonObject report;
    report.insert(QStringLiteral("generatedAt"),
                  QDateTime::currentDateTime().toString(Qt::ISODate));
    report.insert(QStringLiteral("anonymize"), options.anonymize);
    report.insert(QStringLiteral("journal"), options.journal);
    report.insert(QStringLiteral("fileCount"), result.fileCount);
    report.insert(QStringLiteral("issues"), issueArray);
    if (zip.add(QStringLiteral("submission-report.json"),
                QJsonDocument(report).toJson(QJsonDocument::Indented),
                QDateTime::currentDateTime())) {
        ++result.fileCount;
    }
    if (zip.add(QStringLiteral("README_SUBMISSION.txt"),
                submissionReadme(options, result.issues, result.fileCount).toUtf8(),
                QDateTime::currentDateTime())) {
        ++result.fileCount;
    }

    if (!zip.finish()) {
        zip.abort();
        result.error = QStringLiteral("ZIP 收尾失败");
        return result;
    }
    result.ok = true;
    result.packagePath = outZip;
    result.bytes = QFileInfo(outZip).size();
    return result;
}

}  // namespace paper