#include "XlsxReader.h"

#include <QtCore/private/qzipreader_p.h>

#include <QFileInfo>
#include <QXmlStreamReader>

namespace paper {
namespace XlsxReader {
namespace {

int columnFromRef(const QString& ref) {
    int col = 0;
    for (QChar ch : ref) {
        if (ch.isLetter()) {
            const int v = ch.toUpper().unicode() - QLatin1Char('A').unicode() + 1;
            if (v < 1 || v > 26) break;
            col = col * 26 + v;
        } else {
            break;
        }
    }
    return col; // 1-based；非法引用返回 0
}

QStringList parseSharedStrings(const QByteArray& data) {
    QStringList strings;
    QXmlStreamReader xml(data);
    bool inSi = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QLatin1String("si")) inSi = true;
            else if (name == QLatin1String("t") && inSi) strings.append(xml.readElementText());
        } else if (xml.isEndElement() && xml.name() == QLatin1String("si")) {
            inSi = false;
        }
    }
    return strings;
}

/** 首行若只有一个非空单元格且后续行更宽，视为标题行并剥离。 */
int detectDataStart(const QVector<QStringList>& rows) {
    if (rows.size() < 2) return 0;
    int firstNonEmpty = 0;
    for (int c = 0; c < rows.first().size(); ++c) {
        if (!rows.first().at(c).trimmed().isEmpty()) ++firstNonEmpty;
    }
    int laterMax = 0;
    for (int r = 1; r < qMin(rows.size(), 4); ++r) {
        int count = 0;
        for (const QString& cell : rows.at(r)) {
            if (!cell.trimmed().isEmpty()) ++count;
        }
        laterMax = qMax(laterMax, count);
    }
    return (firstNonEmpty <= 1 && laterMax > 1) ? 1 : 0;
}

} // namespace

bool read(const QString& path, QVector<QStringList>& rows, QString& error) {
    rows.clear();
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        error = QStringLiteral("文件不存在：%1").arg(path);
        return false;
    }

    QZipReader zip(path);
    if (!zip.isReadable()) {
        error = QStringLiteral("无法打开工作簿：%1（status=%2）")
                    .arg(fi.fileName()).arg(static_cast<int>(zip.status()));
        return false;
    }

    const QStringList sharedData = [&]() {
        const QByteArray data = zip.fileData(QStringLiteral("xl/sharedStrings.xml"));
        return parseSharedStrings(data);
    }();

    // 定位第一张工作表：优先 sheet1.xml，否则按文件名顺序取第一个 worksheets/*.xml
    QString sheetPath = QStringLiteral("xl/worksheets/sheet1.xml");
    bool hasSheet = false;
    const auto infos = zip.fileInfoList();
    for (const auto& info : infos) {
        if (info.filePath == sheetPath && info.isFile) { hasSheet = true; break; }
    }
    if (!hasSheet) {
        QStringList candidates;
        for (const auto& info : infos) {
            if (info.isFile && info.filePath.startsWith(QStringLiteral("xl/worksheets/"))
                && info.filePath.endsWith(QLatin1String(".xml")))
                candidates.append(info.filePath);
        }
        if (!candidates.isEmpty()) {
            candidates.sort(Qt::CaseInsensitive);
            sheetPath = candidates.first();
            hasSheet = true;
        }
    }
    if (!hasSheet) {
        error = QStringLiteral("工作簿中没有可读取的工作表：%1").arg(fi.fileName());
        return false;
    }

    const QByteArray sheetData = zip.fileData(sheetPath);
    QXmlStreamReader xml(sheetData);
    QVector<QStringList> parsed;
    QString currentCell;
    QString cellType;
    int currentCol = 0;

    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QLatin1String("row")) {
                parsed.append(QStringList());
                currentCol = 0;
            } else if (name == QLatin1String("c")) {
                const QString ref = xml.attributes().value(QLatin1String("r")).toString();
                const QString type = xml.attributes().value(QLatin1String("t")).toString();
                const int col = columnFromRef(ref);
                currentCol = col > 0 ? col - 1 : currentCol;
                cellType = type;
                currentCell.clear();
                while (parsed.last().size() <= currentCol) parsed.last().append(QString());
            } else if (name == QLatin1String("v")) {
                const QString value = xml.readElementText();
                if (cellType == QLatin1String("s")) {
                    bool ok = false;
                    const int idx = value.toInt(&ok);
                    currentCell = (ok && idx >= 0 && idx < sharedData.size())
                        ? sharedData.at(idx) : value;
                } else {
                    currentCell = value;
                }
                parsed.last()[currentCol] = currentCell;
            } else if (name == QLatin1String("t")) {
                const QString value = xml.readElementText();
                if (!value.isEmpty()) {
                    parsed.last()[currentCol] = value;
                }
            }
        } else if (xml.isEndElement() && xml.name() == QLatin1String("c")) {
            currentCol += 1;
            cellType.clear();
            currentCell.clear();
        }
    }
    zip.close();

    if (xml.hasError()) {
        error = QStringLiteral("工作表 XML 解析失败：%1").arg(xml.errorString());
        return false;
    }
    if (parsed.isEmpty()) {
        error = QStringLiteral("工作表为空：%1").arg(fi.fileName());
        return false;
    }

    const int start = detectDataStart(parsed);
    for (int r = start; r < parsed.size(); ++r) rows.append(parsed.at(r));
    if (rows.isEmpty()) {
        error = QStringLiteral("未识别到数据行：%1").arg(fi.fileName());
        return false;
    }
    return true;
}

} // namespace XlsxReader
} // namespace paper
