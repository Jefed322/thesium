#include "KeymapDialog.h"

#include <QAbstractItemView>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace paper {

namespace {
constexpr char kKeymapKey[] = "editor/keymap";
}

KeymapDialog::KeymapDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("keymapDialog"));
    setWindowTitle(QStringLiteral("快捷键映射"));
    resize(520, 360);

    QSettings settings;
    const QMap<QString, QVariant> stored = settings.value(QLatin1String(kKeymapKey)).toMap();
    for (const QString& action : defaultActions()) {
        m_shortcuts.insert(action,
                           stored.contains(action)
                               ? QKeySequence(stored.value(action).toString())
                               : QKeySequence(QKeySequence::UnknownKey));
    }

    auto* root = new QVBoxLayout(this);
    m_table = new QTableWidget(defaultActions().size(), 2, this);
    m_table->setObjectName(QStringLiteral("keymapTable"));
    m_table->setHorizontalHeaderLabels({QStringLiteral("操作"), QStringLiteral("快捷键")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    for (int row = 0; row < defaultActions().size(); ++row) {
        const QString action = defaultActions().at(row);
        m_table->setItem(row, 0, new QTableWidgetItem(action));
        auto* editor = new QKeySequenceEdit(m_shortcuts.value(action), this);
        editor->setObjectName(QStringLiteral("keymapSequence"));
        editor->setProperty("action", action);
        connect(editor, &QKeySequenceEdit::keySequenceChanged, this,
                [this, action](const QKeySequence& sequence) {
                    m_shortcuts.insert(action, sequence);
                });
        m_table->setCellWidget(row, 1, editor);
    }
    m_table->horizontalHeader()->setStretchLastSection(true);
    root->addWidget(m_table);

    auto* buttons = new QHBoxLayout();
    auto* save = new QPushButton(QStringLiteral("保存"), this);
    save->setObjectName(QStringLiteral("keymapSave"));
    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    connect(save, &QPushButton::clicked, this, &KeymapDialog::save);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addStretch(1);
    buttons->addWidget(save);
    buttons->addWidget(close);
    root->addLayout(buttons);
}

QStringList KeymapDialog::defaultActions() {
    return {QStringLiteral("查找"), QStringLiteral("替换"), QStringLiteral("补全"),
            QStringLiteral("折叠"), QStringLiteral("插入引用"), QStringLiteral("编译")};
}

QKeySequence KeymapDialog::shortcut(const QString& action) const {
    return m_shortcuts.value(action);
}

void KeymapDialog::setShortcut(const QString& action, const QKeySequence& sequence) {
    m_shortcuts.insert(action, sequence);
    for (int row = 0; row < m_table->rowCount(); ++row) {
        QTableWidgetItem* item = m_table->item(row, 0);
        if (!item || item->text() != action) continue;
        if (auto* editor = qobject_cast<QKeySequenceEdit*>(m_table->cellWidget(row, 1))) {
            QSignalBlocker blocker(editor);
            editor->setKeySequence(sequence);
        }
        break;
    }
}

void KeymapDialog::save() {
    QSettings settings;
    QMap<QString, QVariant> stored;
    for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
        if (!it.value().isEmpty()) stored.insert(it.key(), it.value().toString());
    }
    settings.setValue(QLatin1String(kKeymapKey), stored);
    settings.sync();
}

} // namespace paper
