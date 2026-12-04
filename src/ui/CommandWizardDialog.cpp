#include "CommandWizardDialog.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace paper {

CommandWizardDialog::CommandWizardDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("commandWizardDialog"));
    setWindowTitle(QStringLiteral("命令向导"));
    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    m_type = new QComboBox(this);
    m_type->setObjectName(QStringLiteral("wizardType"));
    m_type->addItems({QStringLiteral("表格"), QStringLiteral("图片"),
                      QStringLiteral("公式"), QStringLiteral("引用")});
    m_argument = new QLineEdit(this);
    m_argument->setObjectName(QStringLiteral("wizardArgument"));
    m_argument->setPlaceholderText(QStringLiteral("标题 / 路径 / 引用键"));
    m_rows = new QSpinBox(this);
    m_rows->setObjectName(QStringLiteral("wizardRows"));
    m_rows->setRange(1, 20);
    m_rows->setValue(3);
    m_cols = new QSpinBox(this);
    m_cols->setObjectName(QStringLiteral("wizardCols"));
    m_cols->setRange(1, 10);
    m_cols->setValue(3);
    form->addRow(QStringLiteral("类型"), m_type);
    form->addRow(QStringLiteral("参数"), m_argument);
    form->addRow(QStringLiteral("行数"), m_rows);
    form->addRow(QStringLiteral("列数"), m_cols);
    root->addLayout(form);

    auto* buttons = new QHBoxLayout();
    auto* apply = new QPushButton(QStringLiteral("生成"), this);
    apply->setObjectName(QStringLiteral("wizardGenerate"));
    auto* close = new QPushButton(QStringLiteral("关闭"), this);
    buttons->addStretch(1);
    buttons->addWidget(apply);
    buttons->addWidget(close);
    root->addLayout(buttons);

    connect(m_type, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CommandWizardDialog::onTypeChanged);
    connect(m_argument, &QLineEdit::textChanged, this, &CommandWizardDialog::regenerate);
    connect(apply, &QPushButton::clicked, this, &CommandWizardDialog::regenerate);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    regenerate();
}

QString CommandWizardDialog::generatedLatex() const {
    return m_generated;
}

void CommandWizardDialog::regenerate() {
    const QString arg = m_argument->text().trimmed();
    const QString type = m_type->currentText();
    if (type == QStringLiteral("表格")) {
        QString body;
        for (int r = 0; r < m_rows->value(); ++r) {
            for (int c = 0; c < m_cols->value(); ++c) body += QStringLiteral(" & ");
            body.chop(3);
            body += QStringLiteral(" \\\\\n");
        }
        m_generated = QStringLiteral("\\begin{table}[htbp]\n\\centering\n\\caption{%1}\n"
                                     "\\begin{tabular}{%2}\n%3\\end{tabular}\n\\end{table}")
                          .arg(arg.isEmpty() ? QStringLiteral("表格标题") : arg,
                               QString(m_cols->value(), QLatin1Char('c')), body);
    } else if (type == QStringLiteral("图片")) {
        m_generated = QStringLiteral("\\begin{figure}[htbp]\n\\centering\n"
                                     "\\includegraphics[width=0.8\\linewidth]{%1}\n"
                                     "\\caption{%2}\n\\end{figure}")
                          .arg(arg.isEmpty() ? QStringLiteral("figure.png") : arg,
                               arg.isEmpty() ? QStringLiteral("图片标题") : arg);
    } else if (type == QStringLiteral("公式")) {
        m_generated = QStringLiteral("\\begin{equation}\n%1\n\\end{equation}")
                          .arg(arg.isEmpty() ? QStringLiteral("E = mc^2") : arg);
    } else {
        m_generated = QStringLiteral("\\cite{%1}")
                          .arg(arg.isEmpty() ? QStringLiteral("key") : arg);
    }
}

void CommandWizardDialog::onTypeChanged(int) {
    regenerate();
}

} // namespace paper
