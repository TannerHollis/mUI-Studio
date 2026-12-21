// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QObject>

#include "core/Document.h"
#include "core/Project.h"

// What the editor widgets share: the screen that is open, and the selection in it.
//
// The widgets connect to the session and not to a Document, so that the editor
// can show another screen without every widget connecting again. The session
// passes on the signals of the document that is open.
// Create it and use it from the GUI thread only.
class Session : public QObject {
    Q_OBJECT
public:
    // `doc` may be null. The session doesn't own either one.
    Session(Document *doc, Project *project, QObject *parent = nullptr) : QObject(parent), m_project(project)
    {
        if (doc) attach(doc);
    }

    // The screen that is shown, or nullptr.
    Document *doc() const { return m_doc; }
    // The open project. It is always there, but it may not be open.
    Project *project() const { return m_project; }
    // The primary selected element, or nullptr. It is the one that the property panel shows, and the first of `selection()`.
    // The session keeps the uid, so the pointer is never stale.
    Node *selected() const { return (m_doc && !m_uids.isEmpty()) ? m_doc->find(m_uids.first()) : nullptr; }
    // Every selected element, the primary first. The root is never one of several.
    QList<Node *> selection() const
    {
        QList<Node *> out;
        if (!m_doc) return out;
        for (quint64 uid : m_uids)
            if (Node *n = m_doc->find(uid)) out << n;
        return out;
    }
    bool isSelected(const Node *node) const { return node && m_uids.contains(node->uid); }

    // Selects an element, or clears the selection if `node` is null. Emits `selectionChanged()` if it changed.
    void select(Node *node) { setSelection(node ? QList<Node *>{ node } : QList<Node *>()); }

    // Selects these elements. The first is the primary. When there are several, the root can't be one of them.
    // Emits `selectionChanged()` with the primary if the set or the primary changed.
    void setSelection(const QList<Node *> &nodes)
    {
        QList<quint64> uids;
        for (const Node *n : nodes)
            if (n && !uids.contains(n->uid)) uids << n->uid;
        if (uids.size() > 1 && m_doc)
            uids.removeAll(m_doc->root()->uid);
        if (uids == m_uids) return;
        m_uids = uids;
        emit selectionChanged(selected());
    }

    // Adds the element to the selection, or takes it out if it is in. Taking out the primary makes the next one primary.
    void toggle(Node *node)
    {
        if (!node) return;
        QList<Node *> now = selection();
        if (now.contains(node)) now.removeAll(node);
        else now << node;
        setSelection(now);
    }

    // Shows another document. Every view redraws, and nothing is selected.
    void setDocument(Document *doc)
    {
        if (doc == m_doc) return;
        attach(doc);
        m_uids.clear();
        emit documentChanged();
        emit structureChanged();
        emit deviceChanged();
        emit changed();
        emit selectionChanged(nullptr);
    }

signals:
    // The selection changed. `node` is null if nothing is selected.
    void selectionChanged(Node *node);
    // Another screen is shown. The other signals follow it, so a view that only needs those can ignore this one.
    void documentChanged();
    // The signals below pass on those of the document that is shown.
    void attrChanged(Node *node, const QString &name);
    void textChanged(Node *node);
    void structureChanged();
    void changed();
    void deviceChanged();

private:
    void attach(Document *doc)
    {
        for (const QMetaObject::Connection &c : m_links) disconnect(c);
        m_links.clear();
        m_doc = doc;
        if (!doc) return;
        m_links << connect(doc, &Document::attrChanged, this, &Session::attrChanged)
                << connect(doc, &Document::textChanged, this, &Session::textChanged)
                << connect(doc, &Document::structureChanged, this, &Session::structureChanged)
                << connect(doc, &Document::changed, this, &Session::changed)
                << connect(doc, &Document::deviceChanged, this, &Session::deviceChanged)
                << connect(doc, &Document::structureChanged, this, [this] {
                       // An element that is gone leaves the selection. The next one becomes the primary.
                       QList<Node *> alive = selection();
                       if (alive.size() != m_uids.size()) setSelection(alive);
                   });
    }

    Document *m_doc = nullptr;
    Project *m_project;
    QList<quint64> m_uids;              // the primary first
    QList<QMetaObject::Connection> m_links;
};
