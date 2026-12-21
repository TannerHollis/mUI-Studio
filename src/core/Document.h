// SPDX-License-Identifier: GPL-3.0-only
// The document model: the tree of elements that Studio edits.
//
// It mirrors the XML file one to one, with attributes in the order the author
// wrote them, so that saving a file doesn't reshuffle it. The model knows
// nothing about widgets or drawing. Schema.h describes the tags, and
// render/Renderer.h draws a document.
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QSize>
#include <QString>
#include <QUndoStack>
#include <memory>
#include <optional>

// One attribute of an element, in the order that the file has it.
struct Attr {
    QString name;
    QString value;
    bool bare = false;          // written as `checked`, not `checked=""`
};

// One element or comment of a document. A node owns its children. Use it from the GUI thread only.
class Node {
public:
    enum class Kind { Element, Comment };

    // Makes an element with this tag and no attributes, children, or text.
    explicit Node(QString tag);
    // Makes a comment node with this text.
    static Node *comment(QString text);
    // Deletes the children too.
    ~Node();
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    Kind kind = Kind::Element;
    QString tag;                // for a comment: "#comment"
    QList<Attr> attrs;
    QString text;               // the element's own text; a comment's text
    bool cdata = false;         // the text is written as a CDATA section
    Node *parent = nullptr;
    QList<Node *> children;
    const quint64 uid;          // never reused during a session

    // True for an element, false for a comment.
    bool isElement() const { return kind == Kind::Element; }
    // True for a group: a panel that draws no box (`bg="none"`) and only holds elements.
    bool isGroup() const { return kind == Kind::Element && tag == QLatin1String("panel") && attr(QStringLiteral("bg")) == QLatin1String("none"); }
    // Returns the attribute with this name, or nullptr if the element has none.
    const Attr *find(const QString &name) const;
    // Returns the value of an attribute, or `fallback` if the element has none.
    QString attr(const QString &name, const QString &fallback = {}) const;
    // True if the element has this attribute, even with an empty value.
    bool has(const QString &name) const { return find(name) != nullptr; }
    // Returns the position among the siblings, or -1 for a root.
    int indexInParent() const;
    // Returns the number of ancestors. The root has depth 0.
    int depth() const;
    // Returns a copy of this node and everything inside it, with new uids.
    Node *clone() const;
    // Returns true if `other` is this node or inside it.
    bool contains(const Node *other) const;
};

// What the design surface simulates. It is stored in the file as a processing
// instruction, which the runtime ignores:  <?mui-studio width="320" ... ?>
struct DeviceSettings {
    int width = 320;
    int height = 240;
    QString format = QStringLiteral("rgb565");     // rgb565, rgb888, argb8888, gray8, gray4, mono1

    // True if the width, the height, and the format are all equal.
    bool operator==(const DeviceSettings &o) const {
        return width == o.width && height == o.height && format == o.format;
    }
};

// One screen: its tree of elements, its undo history, and the device that it simulates. Create and use it from the
// GUI thread only. Every change goes through a command on `undo()`, which calls the mutation functions below.
class Document : public QObject {
    Q_OBJECT
public:
    // Makes a document with an empty `mui` root.
    explicit Document(QObject *parent = nullptr);
    ~Document() override;

    // The `mui` element at the top of the tree. The document owns it.
    Node *root() const { return m_root.get(); }
    // The undo history of this screen alone. A project edit has its own.
    QUndoStack *undo() { return &m_undo; }

    // The file of this screen, or an empty string if it was never saved.
    const QString &path() const { return m_path; }
    // Sets the file and emits `titleChanged()`.
    void setPath(const QString &path);
    QString title() const;                  // the file name, or "Untitled"
    // True if there are changes that aren't in the file.
    bool isModified() const { return !m_undo.isClean(); }
    // Call it after a save, so that `isModified()` is false until the next edit.
    void markSaved() { m_undo.setClean(); }

    // The size and format that the canvas draws this screen at.
    const DeviceSettings &device() const { return m_device; }
    // Changes the device and emits `deviceChanged()` and `changed()`. It isn't an undo step.
    void setDevice(const DeviceSettings &device);

    // Replaces the whole tree. Clears the undo history.
    void reset(Node *root, const DeviceSettings &device);

    // Finds a node by its uid. Returns nullptr if it has been removed.
    Node *find(quint64 uid) const;

    // Mutations. Commands call these. They do not touch the undo stack.
    // Sets an attribute, or removes it if `value` holds nothing. Emits `attrChanged()` and `changed()` when it changes something.
    void setAttr(Node *node, const QString &name, const std::optional<QString> &value, bool bare = false);
    // Sets the text of an element. Emits `textChanged()` and `changed()`.
    void setText(Node *node, const QString &text);
    // Puts `child` in `parent` at `index`. Emits `structureChanged()`.
    void insert(Node *parent, int index, Node *child);     // takes ownership
    Node *take(Node *node);                                // gives ownership back
    // Moves a node to another position among its siblings. Emits `structureChanged()`.
    void reorder(Node *node, int newIndex);

    // A name that no element uses yet, such as "button3".
    QString uniqueId(const QString &base) const;

signals:
    // An attribute of `node` changed, was added, or was removed.
    void attrChanged(Node *node, const QString &name);
    // The text of `node` changed.
    void textChanged(Node *node);
    void structureChanged();                // elements were added, removed or moved
    void changed();                         // anything at all; the view redraws on this
    void titleChanged();
    void deviceChanged();

private:
    void index(Node *node);
    void unindex(Node *node);

    std::unique_ptr<Node> m_root;
    QUndoStack m_undo;
    QString m_path;
    DeviceSettings m_device;
    QHash<quint64, Node *> m_byUid;
};
