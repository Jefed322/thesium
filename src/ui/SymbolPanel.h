#pragma once

#include <QWidget>
#include <QStringList>

class QComboBox;
class QGridLayout;

namespace paper {

/** TeXstudio 风格符号面板：点击符号即插入当前编辑器。 */
class SymbolPanel : public QWidget {
    Q_OBJECT
public:
    explicit SymbolPanel(QWidget* parent = nullptr);

    static QStringList categories();
    static QStringList symbols(const QString& category);

Q_SIGNALS:
    void symbolSelected(const QString& latex);

private Q_SLOTS:
    void rebuildGrid(int index);

private:
    QComboBox* m_category = nullptr;
    QGridLayout* m_grid = nullptr;
};

} // namespace paper
