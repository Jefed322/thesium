#pragma once

#include <QWidget>
#include <QStringList>
#include <QVector>

class QComboBox;
class QGridLayout;
class QLineEdit;

namespace paper {

struct SymbolEntry {
    QString glyph;
    QString latex;
    QString note;
};

/** TeXstudio 风格符号面板：点击符号即插入当前编辑器，附中文注释与搜索。 */
class SymbolPanel : public QWidget {
    Q_OBJECT
public:
    explicit SymbolPanel(QWidget* parent = nullptr);

    static QStringList categories();
    /** 兼容旧接口：返回指定分类的 LaTeX 命令列表。 */
    static QStringList symbols(const QString& category);
    /** 增强接口：返回字形、命令与中文注释。 */
    static QVector<SymbolEntry> entries(const QString& category);

Q_SIGNALS:
    void symbolSelected(const QString& latex);

private Q_SLOTS:
    void rebuildGrid();
    void onSearchChanged(const QString& text);

private:
    QComboBox* m_category = nullptr;
    QLineEdit* m_search = nullptr;
    QGridLayout* m_grid = nullptr;
    QString m_filter;
};

} // namespace paper
