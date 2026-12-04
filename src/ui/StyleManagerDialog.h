#pragma once

#include <QDialog>
#include <QStringList>

#include "CslStyleRepository.h"

class QLabel;
class QListWidget;
class QListWidgetItem;

namespace paper {

/**
 * 样式管理器：内置样式启停、外部 .csl 导入、.ens 路径登记。
 * .ens 在本产品中只登记路径与启停，不实现解释器，也不随安装包分发。
 */
class StyleManagerDialog : public QDialog {
    Q_OBJECT
public:
    explicit StyleManagerDialog(QWidget* parent = nullptr,
                                const QString& stylesDir = QString());

    QStringList enabledStyleIds() const;
    QStringList registeredEnsPaths() const;

    bool importCslFile(const QString& path, QString* error = nullptr);
    bool registerEnsFile(const QString& path, QString* error = nullptr);
    void setStyleEnabled(const QString& id, bool enabled);

private Q_SLOTS:
    void onImportCsl();
    void onRegisterEns();
    void onOpenStylesDir();
    void onItemChanged(QListWidgetItem* item);

private:
    void persist() const;
    void refreshRegisteredLabel() const;
    static QStringList builtinIds();

    QListWidget* m_styleList = nullptr;
    QLabel* m_note = nullptr;
    QLabel* m_registered = nullptr;
    PaperStudio::Bib::csl::CslStyleRepository m_repo;
    QString m_stylesDir;
    QStringList m_ensPaths;
};

} // namespace paper
