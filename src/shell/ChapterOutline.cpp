#include "ChapterOutline.h"
#include "StructureTree.h"

#include <QTreeWidgetItem>

namespace paper {

namespace {

QTreeWidgetItem* makeGroup(QTreeWidget* tree, const QString& title) {
    auto* group = new QTreeWidgetItem(tree);
    group->setText(0, title);
    group->setData(0, Qt::UserRole + 2, QStringLiteral("group"));
    group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
    return group;
}

void addNodeItem(QTreeWidgetItem* group, StructureNode* node, const QString& label) {
    auto* item = new QTreeWidgetItem(group);
    item->setText(0, label.isEmpty() ? QStringLiteral("(未命名)") : label);
    item->setData(0, Qt::UserRole, node->id);
    item->setData(0, Qt::UserRole + 1, node->sourceStart);
    item->setData(0, Qt::UserRole + 2, QStringLiteral("node"));
    item->setToolTip(0, QStringLiteral("源码偏移 %1").arg(node->sourceStart));
}

void addLineItem(QTreeWidgetItem* group, const QString& label, int line) {
    auto* item = new QTreeWidgetItem(group);
    item->setText(0, label);
    item->setData(0, Qt::UserRole + 1, line);
    item->setData(0, Qt::UserRole + 2, QStringLiteral("line"));
    item->setToolTip(0, QStringLiteral("第 %1 行").arg(line));
}

QString nodeLabel(StructureNode* node) {
    switch (node->role) {
    case StructureRole::Heading: {
        const int level = node->props.value(QStringLiteral("level"), 1).toInt();
        QString title = node->editableText;
        if (title.isEmpty()) title = QStringLiteral("(标题)");
        return QString(qMax(0, level - 1), QChar(0x2003)) + title;
    }
    case StructureRole::Citation:
        return QStringLiteral("[%1]")
            .arg(node->props.value(QStringLiteral("keys")).toStringList().join(QLatin1Char(',')));
    case StructureRole::Figure:
    case StructureRole::Table: {
        QString caption = node->editableText;
        if (caption.isEmpty()) caption = node->props.value(QStringLiteral("path")).toString();
        if (caption.isEmpty()) caption = structureRoleName(node->role);
        return caption;
    }
    case StructureRole::Label:
        return QStringLiteral("#%1")
            .arg(node->props.value(QStringLiteral("key")).toString());
    case StructureRole::MathInline:
    case StructureRole::MathDisplay:
        return node->editableText.isEmpty() ? structureRoleName(node->role)
                                            : node->editableText;
    default:
        return node->editableText.isEmpty() ? structureRoleName(node->role)
                                            : node->editableText;
    }
}

void applyFilterToItem(QTreeWidgetItem* item, const QString& filter) {
    bool visible = filter.isEmpty();
    if (!visible) {
        visible = item->text(0).contains(filter, Qt::CaseInsensitive)
            || item->data(0, Qt::UserRole).toString().contains(filter, Qt::CaseInsensitive);
    }
    for (int i = 0; i < item->childCount(); ++i) {
        applyFilterToItem(item->child(i), filter);
    }
    item->setHidden(!visible && item->childCount() == 0);
    if (!visible && item->childCount() > 0) {
        bool childVisible = false;
        for (int i = 0; i < item->childCount(); ++i) {
            if (!item->child(i)->isHidden()) childVisible = true;
        }
        item->setHidden(!childVisible);
    }
}

} // namespace

ChapterOutline::ChapterOutline(QWidget* parent) : QTreeWidget(parent) {
    setObjectName(QStringLiteral("chapterOutline"));
    setHeaderHidden(true);
    setRootIsDecorated(true);
    setIndentation(14);
    setAlternatingRowColors(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    connect(this, &QTreeWidget::itemActivated,
            this, &ChapterOutline::onItemActivated);
}

void ChapterOutline::setHeadings(const QVector<StructureNode*>& headings) {
    QSignalBlocker blocker(this);
    clear();
    auto* group = makeGroup(this, QStringLiteral("标题"));
    for (StructureNode* node : headings) {
        if (node) addNodeItem(group, node, nodeLabel(node));
    }
    expandAll();
    setFilter(m_filter);
}

void ChapterOutline::setFullStructure(const StructureTree& tree,
                                      const QMap<QString, QList<int>>& missing,
                                      const QSet<int>& compileErrors) {
    QSignalBlocker blocker(this);
    clear();

    auto* headingGroup = makeGroup(this, QStringLiteral("标题"));
    for (StructureNode* node : tree.headings()) {
        addNodeItem(headingGroup, node, nodeLabel(node));
    }

    auto* citeGroup = makeGroup(this, QStringLiteral("引用"));
    for (StructureNode* node : tree.nodesWithRole(StructureRole::Citation)) {
        addNodeItem(citeGroup, node, nodeLabel(node));
    }

    auto* mathGroup = makeGroup(this, QStringLiteral("公式"));
    for (StructureNode* node : tree.nodesWithRole(StructureRole::MathInline)) {
        addNodeItem(mathGroup, node, nodeLabel(node));
    }
    for (StructureNode* node : tree.nodesWithRole(StructureRole::MathDisplay)) {
        addNodeItem(mathGroup, node, nodeLabel(node));
    }

    auto* mediaGroup = makeGroup(this, QStringLiteral("图表"));
    for (StructureNode* node : tree.nodesWithRole(StructureRole::Figure)) {
        addNodeItem(mediaGroup, node, nodeLabel(node));
    }
    for (StructureNode* node : tree.nodesWithRole(StructureRole::Table)) {
        addNodeItem(mediaGroup, node, nodeLabel(node));
    }

    auto* labelGroup = makeGroup(this, QStringLiteral("标签"));
    for (StructureNode* node : tree.nodesWithRole(StructureRole::Label)) {
        addNodeItem(labelGroup, node, nodeLabel(node));
    }

    auto* brokenGroup = makeGroup(this, QStringLiteral("断链"));
    for (auto it = missing.constBegin(); it != missing.constEnd(); ++it) {
        const int line = it.value().isEmpty() ? 1 : it.value().first();
        addLineItem(brokenGroup, QStringLiteral("%1 · 第 %2 行").arg(it.key()).arg(line), line);
    }

    auto* errorGroup = makeGroup(this, QStringLiteral("编译错误"));
    for (int line : compileErrors) {
        addLineItem(errorGroup, QStringLiteral("第 %1 行").arg(line), line);
    }

    expandAll();
    setFilter(m_filter);
}

void ChapterOutline::setFilter(const QString& text) {
    m_filter = text.trimmed();
    for (int i = 0; i < topLevelItemCount(); ++i) {
        applyFilterToItem(topLevelItem(i), m_filter);
    }
}

void ChapterOutline::onItemActivated(QTreeWidgetItem* item, int column) {
    Q_UNUSED(column);
    if (!item) return;
    const QString kind = item->data(0, Qt::UserRole + 2).toString();
    if (kind == QStringLiteral("line")) {
        emit lineActivated(item->data(0, Qt::UserRole + 1).toInt());
        return;
    }
    if (kind != QStringLiteral("node")) return;
    emit nodeActivated(item->data(0, Qt::UserRole).toString(),
                       item->data(0, Qt::UserRole + 1).toInt());
}

} // namespace paper
