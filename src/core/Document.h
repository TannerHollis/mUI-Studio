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

struct Attr {
    QString name;
    QString value;
    bool bare = false;          // written as `checked`, not `checked=""`
};

class Node {
public:
    enum class Kind { Element, Comment };

    explicit Node(QString tag);
    static Node *comment(QString text);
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

    bool isElement() const { return kind == Kind::Element; }
    const Attr *find(const QString &name) const;
    QString attr(const QString &name, const QString &fallback = {}) const;
    bool has(const QString &name) const { return find(name) != nullptr; }
    int indexInParent() const;
    int depth() const;
    // Returns a copy of this node and everything inside it, with new uids.
    Node *clone() const;
    // Returns true if `other` is this node or inside it.
    bool contains(const Node *other) const;
};

// What the design surface simulates. It is stored in the file as a processing
// instruction, which the runtime ignores:  <?mgui-studio width="320" ... ?>
struct DeviceSettings {
    int width = 320;
    int height = 240;
    QString format = QStringLiteral("rgb565");     // rgb565, rgb888, argb8888, gray8, gray4, mono1

    bool operator==(const DeviceSettings &o) const {
        return width == o.width && height == o.height && format == o.format;
    }
};

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject *parent = nullptr);
    ~Document() override;

    Node *root() const { return m_root.get(); }
    QUndoStack *undo() { return &m_undo; }

    const QString &path() const { return m_path; }
    void setPath(const QString &path);
    QString title() const;                  // the file name, or "Untitled"
    bool isModified() const { return !m_undo.isClean(); }
    void markSaved() { m_undo.setClean(); }

    const DeviceSettings &device() const { return m_device; }
    void setDevice(const DeviceSettings &device);

    // Replaces the whole tree. Clears the undo history.
    void reset(Node *root, const DeviceSettings &device);

    // Finds a node by its uid. Returns nullptr if it has been removed.
    Node *find(quint64 uid) const;

    // Mutations. Commands call these. They do not touch the undo stack.
    void setAttr(Node *node, const QString &name, const std::optional<QString> &value, bool bare = false);
    void setText(Node *node, const QString &text);
    void insert(Node *parent, int index, Node *child);     // takes ownership
    Node *take(Node *node);                                // gives ownership back
    void reorder(Node *node, int newIndex);

    // A name that no element uses yet, such as "button3".
    QString uniqueId(const QString &base) const;

signals:
    void attrChanged(Node *node, const QString &name);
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
