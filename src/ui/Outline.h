// SPDX-License-Identifier: GPL-3.0-only
// The document outline: every element, nested the way the document nests them.
// Click to select, and drag to move an element into another container.
#pragma once

#include <QTreeWidget>

#include "core/Session.h"

// Create it and use it from the GUI thread only.
class Outline : public QTreeWidget {
    Q_OBJECT
public:
    // Shows the elements of the screen of `session`, and follows its selection and its edits.
    explicit Outline(Session *session, QWidget *parent = nullptr);
    // Builds the tree again from the document.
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
