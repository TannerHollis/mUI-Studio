// SPDX-License-Identifier: GPL-3.0-only
// Undo commands. Every edit goes through one of these, so that undo and redo
// work the same everywhere, and typing in a field merges into one step.
#pragma once

#include <QPoint>
#include <QUndoCommand>
#include <optional>

#include "core/Document.h"

// The ids that let `mergeWith()` join edits of the same kind into one undo step.
enum CommandId { CmdSetAttr = 1, CmdSetText = 2, CmdMove = 3 };

// Edits to the same property within this many milliseconds become one undo step.
constexpr qint64 kMergeWindowMs = 1500;

// Stores uids, not pointers, so that a command stays valid after a node is
// removed and brought back.
// Sets or removes one attribute. Typing in a field merges into one step. Use all the commands in this file from the GUI
// thread only.
class SetAttrCommand : public QUndoCommand {
public:
    SetAttrCommand(Document *doc, Node *node, QString name, std::optional<QString> value, bool bare = false);
    void undo() override;
    void redo() override;
    int id() const override { return CmdSetAttr; }
    bool mergeWith(const QUndoCommand *other) override;

private:
    Document *m_doc;
    quint64 m_uid;
    QString m_name;
    std::optional<QString> m_old, m_new;
    bool m_oldBare = false, m_bare;
    qint64 m_time;
};

// Sets the text of an element, such as the rules of a style element or the code of a script.
class SetTextCommand : public QUndoCommand {
public:
    SetTextCommand(Document *doc, Node *node, QString text);
    void undo() override;
    void redo() override;
    int id() const override { return CmdSetText; }
    bool mergeWith(const QUndoCommand *other) override;

private:
    Document *m_doc;
    quint64 m_uid;
    QString m_old, m_new;
    qint64 m_time;
};

// Adds `node` (which the command then owns until it is added) to `parent`.
class InsertCommand : public QUndoCommand {
public:
    InsertCommand(Document *doc, Node *parent, int index, Node *node, const QString &text);
    ~InsertCommand() override;
    void undo() override;
    void redo() override;

private:
    Document *m_doc;
    quint64 m_parent;
    int m_index;
    Node *m_node;
    bool m_owned = true;
};

// Takes `node` out of its parent. The command keeps it, so that Undo puts it back.
class RemoveCommand : public QUndoCommand {
public:
    RemoveCommand(Document *doc, Node *node);
    ~RemoveCommand() override;
    void undo() override;
    void redo() override;

private:
    Document *m_doc;
    quint64 m_parent;
    int m_index;
    Node *m_node;
    bool m_owned = false;
};

// Moves a node to another parent or position.
class MoveCommand : public QUndoCommand {
public:
    MoveCommand(Document *doc, Node *node, Node *newParent, int newIndex);
    void undo() override;
    void redo() override;

private:
    void put(quint64 parent, int index);
    Document *m_doc;
    quint64 m_uid, m_oldParent, m_newParent;
    int m_oldIndex, m_newIndex;
};

namespace Edit {

// Convenience wrappers that build the command and push it on the undo stack of the document.

// Sets an attribute, or removes it if `value` holds nothing. `text` names the step in the Edit menu.
void setAttr(Document *doc, Node *node, const QString &name, const std::optional<QString> &value,
             const QString &text = {});
// Sets several attributes as one undo step, such as x and y while dragging.
void setAttrs(Document *doc, Node *node, const QList<std::pair<QString, std::optional<QString>>> &changes,
              const QString &text);
// Adds an element at `pos`, or at the end of the parent if `pos` doesn't matter. In a row, column or grid, the layout
// places it, so it gets no x and y. `index` is its place among the children, or -1 for the end.
Node *add(Document *doc, Node *parent, const QString &tag, QPoint pos, int index = -1);
// Removes the nodes as one undo step.
void remove(Document *doc, const QList<Node *> &nodes);
// Copies a node and its children next to it, with new ids, and returns the copy.
Node *duplicate(Document *doc, Node *node);
// Moves a node into `newParent` at `newIndex`, as one undo step.
void move(Document *doc, Node *node, Node *newParent, int newIndex);
// Moves the nodes one place later (`direction` 1) or earlier (-1) among their siblings, as one undo step, and does nothing
// (and records nothing) when none can move. See Arrange::zSteps().
void restackStep(Document *doc, const QList<Node *> &nodes, int direction);

}  // namespace Edit

// Changes the simulated device, so that it can be undone like any other edit.
class SetDeviceCommand : public QUndoCommand {
public:
    SetDeviceCommand(Document *doc, DeviceSettings device);
    void undo() override { m_doc->setDevice(m_old); }
    void redo() override { m_doc->setDevice(m_new); }

private:
    Document *m_doc;
    DeviceSettings m_old, m_new;
};
