#pragma once

#include <QObject>

#include "core/Document.h"
#include "core/Project.h"

// What the editor widgets share: the screen that is open, and the selection in it.
//
// The widgets connect to the session and not to a Document, so that the editor
// can show another screen without every widget connecting again. The session
// passes on the signals of the document that is open.
class Session : public QObject {
    Q_OBJECT
public:
    Session(Document *doc, Project *project, QObject *parent = nullptr) : QObject(parent), m_project(project)
    {
        if (doc) attach(doc);
    }

    Document *doc() const { return m_doc; }
    Project *project() const { return m_project; }
    Node *selected() const { return (m_doc && m_uid) ? m_doc->find(m_uid) : nullptr; }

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
    void selectionChanged(Node *node);
    void documentChanged();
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
