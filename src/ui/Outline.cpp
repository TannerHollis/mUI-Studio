// SPDX-License-Identifier: GPL-3.0-only
#include "ui/Outline.h"

#include <QDropEvent>

#include "core/Commands.h"
#include "core/Schema.h"
#include "ui/Theme.h"

Outline::Outline(Session *session, QWidget *parent) : QTreeWidget(parent), m_session(session)
{
    setHeaderHidden(true);
    setIndentation(14);
    setIconSize(QSize(16, 16));
    setEditTriggers(NoEditTriggers);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::InternalMove);
    setSelectionMode(QAbstractItemView::SingleSelection);

    connect(session, &Session::structureChanged, this, &Outline::rebuild);
    connect(session, &Session::attrChanged, this, [this](Node *n, const QString &name) {
        if (name != QLatin1String("id")) return;
        if (auto *it = itemFor(n->uid)) it->setText(0, label(n));
    });
    connect(session, &Session::selectionChanged, this, [this](Node *n) {
        m_syncing = true;
        if (auto *it = n ? itemFor(n->uid) : nullptr) {
            setCurrentItem(it);
            scrollToItem(it);
        } else {
            clearSelection();
        }
        m_syncing = false;
    });
    connect(this, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
        if (m_syncing || !it) return;
        m_session->select(m_session->doc()->find(it->data(0, Qt::UserRole).toULongLong()));
    });
    rebuild();
}

QString Outline::label(const Node *n) const
{
    const QString id = n->attr("id");
    if (!id.isEmpty()) return id;
    return n->tag == QLatin1String("mui") ? QStringLiteral("mUI") : n->tag;     // the root shows the name, not its tag
}

QTreeWidgetItem *Outline::itemFor(quint64 uid) const
{
    QTreeWidgetItemIterator it(const_cast<Outline *>(this));
    for (; *it; ++it)
        if ((*it)->data(0, Qt::UserRole).toULongLong() == uid) return *it;
    return nullptr;
}

void Outline::build(QTreeWidgetItem *parent, Node *node)
{
    auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(this);
    item->setText(0, label(node));
    item->setData(0, Qt::UserRole, node->uid);
    item->setIcon(0, Icons::get(node->tag == "mui" ? "mui" : node->tag));
    item->setToolTip(0, node->tag);
    const TagDef *def = Schema::find(node->tag);
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (parent) f |= Qt::ItemIsDragEnabled;
    if (node->tag == "mui" || (def && def->container)) f |= Qt::ItemIsDropEnabled;
    item->setFlags(f);
    for (Node *c : node->children)
        if (c->isElement()) build(item, c);
    item->setExpanded(true);
}

void Outline::rebuild()
{
    m_syncing = true;
    clear();
    build(nullptr, m_session->doc()->root());
    if (Node *s = m_session->selected())
        if (auto *it = itemFor(s->uid)) setCurrentItem(it);
    m_syncing = false;
}

void Outline::dropEvent(QDropEvent *e)
{
    // The tree widget would move the item itself. Studio turns the drop into an
    // undoable edit, and lets the document rebuild the tree.
    QTreeWidgetItem *dragged = currentItem();
    QTreeWidgetItem *target = itemAt(e->position().toPoint());
    if (!dragged || !target || dragged == target) { e->ignore(); return; }
    Document *doc = m_session->doc();
    Node *node = doc->find(dragged->data(0, Qt::UserRole).toULongLong());
    Node *over = doc->find(target->data(0, Qt::UserRole).toULongLong());
    if (!node || !over) { e->ignore(); return; }

    Node *newParent;
    int index;
    const QRect r = visualItemRect(target);
    const int y = e->position().toPoint().y();
    const bool container = target->flags() & Qt::ItemIsDropEnabled;
    if (container && y > r.top() + r.height() / 4 && y < r.bottom() - r.height() / 4) {
        newParent = over;
        index = int(over->children.size());
    } else if (over->parent) {
        newParent = over->parent;
        index = over->indexInParent() + (y > r.center().y() ? 1 : 0);
    } else {
        e->ignore();
        return;
    }
    if (node->parent == newParent && node->indexInParent() < index) --index;
    e->ignore();
    Edit::move(doc, node, newParent, index);
}
