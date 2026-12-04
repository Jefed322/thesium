#pragma once

#include "FindReplaceHelper.h"

#include <QWidget>

class QCheckBox;
class QLineEdit;
class QPushButton;

namespace paper {

/** 可视化模式的查找/替换条，复用于 Word 壳导航区。 */
class FindReplaceBar : public QWidget {
    Q_OBJECT

public:
    explicit FindReplaceBar(QWidget* parent = nullptr);

    FindReplaceOptions options() const;
    void setOptions(const FindReplaceOptions& options);
    static QString replaceAllInText(const QString& text, const QString& find,
                                    const QString& replacement,
                                    const FindReplaceOptions& options);

Q_SIGNALS:
    void findRequested(const QString& text, bool backward);
    void replaceRequested(const QString& find, const QString& replacement);
    void replaceAllRequested(const QString& find, const QString& replacement);
    void findRequestedWithOptions(const QString& text, bool backward,
                                  const FindReplaceOptions& options);
    void replaceAllRequestedWithOptions(const QString& find, const QString& replacement,
                                        const FindReplaceOptions& options);
    void closeRequested();

private:
    void emitFind(bool backward);
    void emitReplaceAll();

    QLineEdit* m_find = nullptr;
    QLineEdit* m_replace = nullptr;
    QPushButton* m_prev = nullptr;
    QPushButton* m_next = nullptr;
    QCheckBox* m_regex = nullptr;
    QCheckBox* m_case = nullptr;
    QCheckBox* m_wholeWord = nullptr;
};

} // namespace paper
