// SPDX-License-Identifier: GPL-3.0-only
#include "core/Commands.h"

#include <QDateTime>

#include "core/Arrange.h"
#include "core/Schema.h"

// ----------------------------------------------------------------- SetAttr

SetAttrCommand::SetAttrCommand(Document *doc, Node *node, QString name, std::optional<QString> value, bool bare)
    : m_doc(doc), m_uid(node->uid), m_name(std::move(name)), m_new(std::move(value)), m_bare(bare),
      m_time(QDateTime::currentMSecsSinceEpoch())
{
    if (const Attr *a = node->find(m_name)) { m_old = a->value; m_oldBare = a->bare; }
    setText(QObject::tr("Change %1").arg(m_name));
}

void SetAttrCommand::undo() { if (Node *n = m_doc->find(m_uid)) m_doc->setAttr(n, m_name, m_old, m_oldBare); }
void SetAttrCommand::redo() { if (Node *n = m_doc->find(m_uid)) m_doc->setAttr(n, m_name, m_new, m_bare); }

bool SetAttrCommand::mergeWith(const QUndoCommand *other)
{
    auto *o = static_cast<const SetAttrCommand *>(other);
    if (o->m_uid != m_uid || o->m_name != m_name || o->m_time - m_time > kMergeWindowMs) return false;
    m_time = o->m_time;
    m_new = o->m_new;
    m_bare = o->m_bare;
    return true;
}

// ----------------------------------------------------------------- SetText

SetTextCommand::SetTextCommand(Document *doc, Node *node, QString text)
    : m_doc(doc), m_uid(node->uid), m_old(node->text), m_new(std::move(text)),
      m_time(QDateTime::currentMSecsSinceEpoch())
{
    setText(QObject::tr("Change text"));
}

void SetTextCommand::undo() { if (Node *n = m_doc->find(m_uid)) m_doc->setText(n, m_old); }
void SetTextCommand::redo() { if (Node *n = m_doc->find(m_uid)) m_doc->setText(n, m_new); }

bool SetTextCommand::mergeWith(const QUndoCommand *other)
{
    auto *o = static_cast<const SetTextCommand *>(other);
    if (o->m_uid != m_uid || o->m_time - m_time > kMergeWindowMs) return false;
    m_time = o->m_time;
    m_new = o->m_new;
    return true;
}

// ------------------------------------------------------------- Insert/Remove

InsertCommand::InsertCommand(Document *doc, Node *parent, int index, Node *node, const QString &text)
    : m_doc(doc), m_parent(parent->uid), m_index(index), m_node(node)
{
    setText(text);
}

InsertCommand::~InsertCommand() { if (m_owned) delete m_node; }

void InsertCommand::redo()
{
    if (Node *p = m_doc->find(m_parent)) { m_doc->insert(p, m_index, m_node); m_owned = false; }
}

void InsertCommand::undo()
{
    m_doc->take(m_node);
    m_owned = true;
}

RemoveCommand::RemoveCommand(Document *doc, Node *node)
    : m_doc(doc), m_parent(node->parent ? node->parent->uid : 0), m_index(node->indexInParent()), m_node(node)
{
    setText(QObject::tr("Delete %1").arg(node->tag));
}

RemoveCommand::~RemoveCommand() { if (m_owned) delete m_node; }

void RemoveCommand::redo()
{
    m_doc->take(m_node);
    m_owned = true;
}

void RemoveCommand::undo()
{
    if (Node *p = m_doc->find(m_parent)) { m_doc->insert(p, m_index, m_node); m_owned = false; }
}

// -------------------------------------------------------------------- Move

MoveCommand::MoveCommand(Document *doc, Node *node, Node *newParent, int newIndex)
    : m_doc(doc), m_uid(node->uid), m_oldParent(node->parent->uid), m_newParent(newParent->uid),
      m_oldIndex(node->indexInParent()), m_newIndex(newIndex)
{
    setText(QObject::tr("Move %1").arg(node->tag));
}

void MoveCommand::put(quint64 parent, int index)
{
    Node *n = m_doc->find(m_uid);
    Node *p = m_doc->find(parent);
    if (!n || !p) return;
    if (n->parent == p) { m_doc->reorder(n, index); return; }
    m_doc->take(n);
    m_doc->insert(p, index, n);
}

void MoveCommand::redo() { put(m_newParent, m_newIndex); }
void MoveCommand::undo() { put(m_oldParent, m_oldIndex); }

// -------------------------------------------------------------------- Edit

namespace Edit {

void setAttr(Document *doc, Node *node, const QString &name, const std::optional<QString> &value, const QString &text)
{
    const Attr *cur = node->find(name);
    if (cur ? (value && cur->value == *value) : !value) return;
    auto *c = new SetAttrCommand(doc, node, name, value);
    if (!text.isEmpty()) c->setText(text);
    doc->undo()->push(c);
}

void setAttrs(Document *doc, Node *node, const QList<std::pair<QString, std::optional<QString>>> &changes,
              const QString &text)
{
    doc->undo()->beginMacro(text);
    for (const auto &c : changes) setAttr(doc, node, c.first, c.second);
    doc->undo()->endMacro();
}

Node *add(Document *doc, Node *parent, const QString &tag, QPoint pos, int index)
{
    const TagDef *def = Schema::find(tag);
    if (!def) return nullptr;
    Node *n = new Node(tag);
    n->attrs.append({ "id", doc->uniqueId(tag), false });
    if (!def->popup) {
        if (!Schema::placesChildren(parent->tag)) {
            n->attrs.append({ "x", QString::number(pos.x()), false });
            n->attrs.append({ "y", QString::number(pos.y()), false });
        }
        if (def->defaultSize.width() > 0) n->attrs.append({ "w", QString::number(def->defaultSize.width()), false });
        if (def->defaultSize.height() > 0) n->attrs.append({ "h", QString::number(def->defaultSize.height()), false });
    }
    for (const auto &d : def->defaults) n->attrs.append({ d.first, QString(d.second).replace("%1", "1"), false });
    if (def->hasText) n->text = def->defaultText;
    int number = 0;
    for (const QString &childTag : def->children) {
        const TagDef *cd = Schema::find(childTag);
        auto *child = new Node(childTag);
        ++number;
        if (cd) for (const auto &d : cd->defaults) child->attrs.append({ d.first, QString(d.second).replace("%1", QString::number(number)), false });
        child->parent = n;
        n->children.append(child);
    }
    doc->undo()->push(new InsertCommand(doc, parent, index < 0 ? int(parent->children.size()) : qMin(index, int(parent->children.size())), n,
                                        QObject::tr("Add %1").arg(def->title)));
    return n;
}

void remove(Document *doc, const QList<Node *> &nodes)
{
    QList<Node *> roots;
    for (Node *n : nodes)
        if (n != doc->root() && n->parent) roots << n;
    if (roots.isEmpty()) return;
    doc->undo()->beginMacro(roots.size() == 1 ? QObject::tr("Delete %1").arg(roots[0]->tag)
                                              : QObject::tr("Delete %1 elements").arg(roots.size()));
    for (Node *n : roots) doc->undo()->push(new RemoveCommand(doc, n));
    doc->undo()->endMacro();
}

Node *duplicate(Document *doc, Node *node)
{
    if (!node->parent) return nullptr;
    Node *copy = node->clone();
    if (const Attr *id = copy->find("id")) {
        QString base = id->value;
        while (!base.isEmpty() && base.back().isDigit()) base.chop(1);
        doc->setAttr(copy, "id", doc->uniqueId(base.isEmpty() ? node->tag : base));
    }
    for (const char *k : { "x", "y" }) {
        const QString v = copy->attr(k);
        bool ok = false;
        const int n = v.toInt(&ok);
        if (ok) doc->setAttr(copy, k, QString::number(n + 8));
    }
    doc->undo()->push(new InsertCommand(doc, node->parent, node->indexInParent() + 1, copy,
                                        QObject::tr("Duplicate %1").arg(node->tag)));
    return copy;
}

void move(Document *doc, Node *node, Node *newParent, int newIndex)
{
    if (!node->parent || node->contains(newParent)) return;
    doc->undo()->push(new MoveCommand(doc, node, newParent, newIndex));
}

void restackStep(Document *doc, const QList<Node *> &nodes, int direction)
{
    QList<Node *> parents;
    for (Node *n : nodes)
        if (n->parent && !parents.contains(n->parent)) parents << n->parent;
    auto plan = [&](Node *parent, QList<Node *> *kids) {
        QList<bool> flags;
        for (Node *k : parent->children)
            if (k->isElement()) { *kids << k; flags << nodes.contains(k); }
        return Arrange::zSteps(flags, direction);
    };
    bool any = false;
    for (Node *parent : parents) {
        QList<Node *> kids;
        if (!plan(parent, &kids).isEmpty()) any = true;
    }
    if (!any) return;
    doc->undo()->beginMacro(direction > 0 ? QObject::tr("Bring forward") : QObject::tr("Send backward"));
    for (Node *parent : parents) {
        QList<Node *> kids;
        for (const auto &step : plan(parent, &kids))
            move(doc, kids[step.first], parent, parent->children.indexOf(kids[step.second]));
    }
    doc->undo()->endMacro();
}

}  // namespace Edit

SetDeviceCommand::SetDeviceCommand(Document *doc, DeviceSettings device)
    : m_doc(doc), m_old(doc->device()), m_new(std::move(device))
{
    setText(QObject::tr("Change device"));
}
