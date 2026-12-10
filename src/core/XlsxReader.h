#pragma once

#include "WizardData.h"

#include <QString>

namespace paper {

/** 零第三方依赖的 .xlsx 读取器：用 Qt 内置 ZIP + XML 读取单元格文本矩阵。 */
namespace XlsxReader {

/**
 * 读取首个工作表为字符串矩阵。
 * @param path   .xlsx 绝对路径（支持中文路径）
 * @param rows   输出：按行排列的单元格文本
 * @param error  输出：失败原因（用户可读中文）
 * @return 成功 true
 */
bool read(const QString& path, QVector<QStringList>& rows, QString& error);

} // namespace XlsxReader
} // namespace paper
