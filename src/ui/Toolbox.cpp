// SPDX-License-Identifier: GPL-3.0-only
#include "ui/Toolbox.h"

#include <QMimeData>

#include "core/Project.h"
#include "core/Schema.h"
#include "core/TargetProfile.h"
#include "ui/Theme.h"

Toolbox::Toolbox(QWidget *parent) : QTreeWidget(parent)
{
    setHeaderHidden(true);
    setRootIsDecorated(true);
    setIndentation(12);
    setDragEnabled(true);
    setDragDropMode(QAbstractItemView::DragOnly);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setEditTriggers(NoEditTriggers);
    setIconSize(QSize(16, 16));
    connect(this, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
        const QString tag = it->data(0, Qt::UserRole).toString();
        if (!tag.isEmpty()) emit activated(tag);
    });
    rebuild();
}

void Toolbox::rebuild()
{
    clear();
    QHash<QString, QTreeWidgetItem *> groups;
    const QStringList order = { "Common", "Containers", "Layout" };
    for (const QString &g : order) {
        auto *item = new QTreeWidgetItem(this, { g });
        QFont f = item->font(0);
        f.setBold(true);
        item->setFont(0, f);
        item->setFlags(Qt::ItemIsEnabled);
        item->setExpanded(true);
        groups.insert(g, item);
    }
    for (const TagDef &t : Schema::tags()) {
        if (t.group.isEmpty()) continue;       // a tab is added with its tab view
        auto *item = new QTreeWidgetItem(groups.value(t.group), { t.title });
        item->setIcon(0, Icons::get(t.tag));
        item->setData(0, Qt::UserRole, t.tag);
        item->setToolTip(0, t.help);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        if (m_project && !Targets::tagAllowed(m_project->target, t.tag)) {
            item->setFlags(Qt::NoItemFlags);                  // not for this board
            item->setToolTip(0, Targets::whyTagOff(m_project->target, t.tag));
        }
    }
}

void Toolbox::setProject(const Project *project)
{
    m_project = project;
    rebuild();
}

QMimeData *Toolbox::mimeData(const QList<QTreeWidgetItem *> &items) const
{
    if (items.isEmpty()) return nullptr;
    const QString tag = items.first()->data(0, Qt::UserRole).toString();
    if (tag.isEmpty()) return nullptr;
    auto *m = new QMimeData;
    m->setData("application/x-mui-tag", tag.toUtf8());
    return m;
}
