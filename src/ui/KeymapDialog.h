#pragma once

#include <QDialog>
#include <QKeySequence>
#include <QMap>
#include <QStringList>

class QKeySequenceEdit;
class QTableWidget;

namespace paper {

/** TeXstudio 风格快捷键映射对话框；自定义映射写入 QSettings。 */
class KeymapDialog : public QDialog {
    Q_OBJECT
public:
    explicit KeymapDialog(QWidget* parent = nullptr);

    static QStringList defaultActions();
    QKeySequence shortcut(const QString& action) const;
    void setShortcut(const QString& action, const QKeySequence& sequence);
    void save();

private:
    QTableWidget* m_table = nullptr;
    QMap<QString, QKeySequence> m_shortcuts;
};

} // namespace paper
