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
    // The selected element, or nullptr. The session keeps the uid, so the pointer is never stale.
    Node *selected() const { return (m_doc && m_uid) ? m_doc->find(m_uid) : nullptr; }

    // Selects an element, or clears the selection if `node` is null. Emits `selectionChanged()` if it changed.
    void select(Node *node)
    {
        const quint64 uid = node ? node->uid : 0;
        if (uid == m_uid) return;
        m_uid = uid;
        emit selectionChanged(node);
    }

    // Shows another document. Every view redraws, and nothing is selected.
    void setDocument(Document *doc)
    {
        if (doc == m_doc) return;
        attach(doc);
        m_uid = 0;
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
                       if (m_uid && !m_doc->find(m_uid)) select(nullptr);
                   });
    }

    Document *m_doc = nullptr;
    Project *m_project;
    quint64 m_uid = 0;
    QList<QMetaObject::Connection> m_links;
};
