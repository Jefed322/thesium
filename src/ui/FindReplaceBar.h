#pragma once

#include <QWidget>

class QLineEdit;
class QPushButton;

namespace paper {

/** 可视化模式的查找/替换条，复用于 Word 壳导航区。 */
class FindReplaceBar : public QWidget {
    Q_OBJECT

public:
    explicit FindReplaceBar(QWidget* parent = nullptr);

Q_SIGNALS:
    void findRequested(const QString& text, bool backward);
    void replaceRequested(const QString& find, const QString& replacement);
    void replaceAllRequested(const QString& find, const QString& replacement);
    void closeRequested();

private:
    QLineEdit* m_find = nullptr;
    QLineEdit* m_replace = nullptr;
    QPushButton* m_prev = nullptr;
    QPushButton* m_next = nullptr;
};

} // namespace paper
