// SPDX-License-Identifier: GPL-3.0-only
#include "core/Document.h"

#include <QFileInfo>
#include <QSet>
#include <atomic>

namespace {
std::atomic<quint64> g_nextUid{1};
}

Node::Node(QString t) : tag(std::move(t)), uid(g_nextUid++) {}

Node *Node::comment(QString text)
{
    auto *n = new Node(QStringLiteral("#comment"));
    n->kind = Kind::Comment;
    n->text = std::move(text);
    return n;
}

Node::~Node() { qDeleteAll(children); }

const Attr *Node::find(const QString &name) const
{
    for (const Attr &a : attrs)
        if (a.name == name) return &a;
    return nullptr;
}

QString Node::attr(const QString &name, const QString &fallback) const
{
    const Attr *a = find(name);
    return a ? a->value : fallback;
}

int Node::indexInParent() const { return parent ? int(parent->children.indexOf(const_cast<Node *>(this))) : -1; }

int Node::depth() const
{
    int d = 0;
    for (const Node *p = parent; p; p = p->parent) ++d;
    return d;
}

Node *Node::clone() const
{
    Node *copy = new Node(tag);
    copy->kind = kind;
    copy->attrs = attrs;
    copy->text = text;
    copy->cdata = cdata;
    for (const Node *c : children) {
        Node *cc = c->clone();
        cc->parent = copy;
        copy->children.append(cc);
    }
    return copy;
}

bool Node::contains(const Node *other) const
{
    for (; other; other = other->parent)
        if (other == this) return true;
    return false;
}

// -------------------------------------------------------------------- Document

Document::Document(QObject *parent) : QObject(parent), m_root(new Node(QStringLiteral("mui")))
{
    index(m_root.get());
    connect(&m_undo, &QUndoStack::cleanChanged, this, &Document::titleChanged);
}

Document::~Document() = default;

void Document::setPath(const QString &path)
{
    m_path = path;
    emit titleChanged();
}

QString Document::title() const
{
    return m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).fileName().remove(QLatin1Char('#'));
}

void Document::setDevice(const DeviceSettings &device)
{
    if (device == m_device) return;
    m_device = device;
    emit deviceChanged();
    emit changed();
}

void Document::index(Node *node)
{
    m_byUid.insert(node->uid, node);
    for (Node *c : node->children) index(c);
}

void Document::unindex(Node *node)
{
    m_byUid.remove(node->uid);
    for (Node *c : node->children) unindex(c);
}

void Document::reset(Node *root, const DeviceSettings &device)
{
    m_undo.clear();
    m_byUid.clear();
    m_root.reset(root);
    index(m_root.get());
    m_device = device;
    emit structureChanged();
    emit deviceChanged();
    emit changed();
}

Node *Document::find(quint64 uid) const { return m_byUid.value(uid, nullptr); }

void Document::setAttr(Node *node, const QString &name, const std::optional<QString> &value, bool bare)
{
    for (int i = 0; i < node->attrs.size(); ++i) {
        if (node->attrs[i].name != name) continue;
        if (!value) node->attrs.removeAt(i);
        else { node->attrs[i].value = *value; node->attrs[i].bare = bare && value->isEmpty(); }
        emit attrChanged(node, name);
        emit changed();
        return;
    }
    if (!value) return;
    node->attrs.append({ name, *value, bare && value->isEmpty() });
    emit attrChanged(node, name);
    emit changed();
}

void Document::setText(Node *node, const QString &text)
{
    if (node->text == text) return;
    node->text = text;
    emit textChanged(node);
    emit changed();
}

void Document::insert(Node *parent, int index, Node *child)
{
    index = qBound(0, index, int(parent->children.size()));
    child->parent = parent;
    parent->children.insert(index, child);
    this->index(child);
    emit structureChanged();
    emit changed();
}

Node *Document::take(Node *node)
{
    Node *parent = node->parent;
    if (!parent) return node;
    parent->children.removeOne(node);
    node->parent = nullptr;
    unindex(node);
    emit structureChanged();
    emit changed();
    return node;
}

void Document::reorder(Node *node, int newIndex)
{
    Node *parent = node->parent;
    if (!parent) return;
    const int from = parent->children.indexOf(node);
    newIndex = qBound(0, newIndex, int(parent->children.size()) - 1);
    if (from == newIndex) return;
    parent->children.move(from, newIndex);
    emit structureChanged();
    emit changed();
}

QString Document::uniqueId(const QString &base) const
{
    QSet<QString> used;
    for (auto it = m_byUid.cbegin(); it != m_byUid.cend(); ++it) {
        const Attr *a = it.value()->find(QStringLiteral("id"));
        if (a) used.insert(a->value);
    }
    for (int n = 1;; ++n) {
        const QString candidate = base + QString::number(n);
        if (!used.contains(candidate)) return candidate;
    }
}
