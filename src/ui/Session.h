// The state that the panes share: the document and the selected element.
#pragma once

#include <QObject>

#include "core/Document.h"

class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(Document *doc, QObject *parent = nullptr) : QObject(parent), m_doc(doc)
    {
        connect(doc, &Document::structureChanged, this, [this] {
            if (m_uid && !m_doc->find(m_uid)) select(nullptr);
        });
    }

    Document *doc() const { return m_doc; }
    Node *selected() const { return m_uid ? m_doc->find(m_uid) : nullptr; }

    void select(Node *node)
    {
        const quint64 uid = node ? node->uid : 0;
        if (uid == m_uid) return;
        m_uid = uid;
        emit selectionChanged(node);
    }

signals:
    void selectionChanged(Node *node);

private:
    Document *m_doc;
    quint64 m_uid = 0;
};
