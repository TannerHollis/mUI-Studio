// The document outline: every element, nested the way the document nests them.
// Click to select, and drag to move an element into another container.
#pragma once

#include <QTreeWidget>

#include "core/Session.h"

class Outline : public QTreeWidget {
    Q_OBJECT
public:
    explicit Outline(Session *session, QWidget *parent = nullptr);
    void rebuild();

protected:
    void dropEvent(QDropEvent *e) override;

private:
    void build(QTreeWidgetItem *parent, Node *node);
    QString label(const Node *n) const;
    QTreeWidgetItem *itemFor(quint64 uid) const;
    Session *m_session;
    bool m_syncing = false;
};
