// SPDX-License-Identifier: GPL-3.0-only
// What Studio knows about each tag: how it appears in the toolbox, and which
// properties it has. The names match the attributes that the runtime reads
// (see rt/src/mui_rt.c and rt/src/mui_rt_tags.c).
#pragma once

#include <QList>
#include <QSize>
#include <QString>
#include <QStringList>
#include <utility>

// What kind of value a property holds, which decides the editor that the property grid shows.
enum class PropType {
    Text,           // free text
    Integer,
    Dimension,      // a number of pixels, or a percentage such as 50%
    Boolean,
    Color,
    Choice,
    Opacity,        // 0 to 255
    Font,
    Image,
    Handler,        // the name of an event handler
    Screen,         // the name of a screen of the project
    Tracks,         // the sizes of the rows or columns of a grid, such as 28,1fr
    Buttons,        // the names of the buttons of a dialog
    Items,          // the rows of a list box, such as One|Two
    Tabs            // the tabs of a tab view: a list that is the children, and not an attribute
};

// One property of a tag, which is one attribute that the property grid edits.
struct PropDef {
    QString name;               // the attribute name
    QString label;              // what the property grid shows
    PropType type = PropType::Text;
    QString category;
    QString fallback;           // the value when the attribute is absent
    QStringList choices;
    QString noValue;            // for a choice with no default: what the empty choice says, such as "(from container)"
    int min = 0, max = 100000;
    QStringList parents;        // if set, it applies only to a child of one of these tags, such as "row,column"
    QString help;
};

// One tag: how the toolbox shows it, and what a new element of it starts with.
struct TagDef {
    QString tag;
    QString title;              // "Button"
    QString group;              // the toolbox group
    QString help;
    QSize defaultSize;          // what a new element gets when dropped
    bool container = false;     // other elements can go inside it
    bool hasText = false;       // the element's text is its content
    QString defaultText;
    QString textLabel = QStringLiteral("Text");
    QList<PropDef> props;       // the properties of this tag alone
    bool popup = false;         // the runtime centers it, so it has no position or size
    QList<std::pair<QString, QString>> defaults;   // attributes that a new element gets; "%1" is the child number
    QStringList children;       // tags of the children that a new element gets
    bool layout = false;        // it places its children (row, column, grid), so they have no x and y of their own
};

class Node;

namespace Schema {

// Every tag that Studio knows, in the order of the toolbox.
const QList<TagDef> &tags();
// Finds a tag. Returns nullptr if Studio doesn't know it.
const TagDef *find(const QString &tag);

// The common properties first, then the tag's own.
// `parentTag` is the tag of the element's parent. A child of a row, column or grid has no position of its own, and
// has the properties that the layout reads.
QList<PropDef> propertiesFor(const QString &tag, const QString &parentTag = {});
// True if the tag is a row, a column, or a grid.
bool placesChildren(const QString &tag);
// Finds one property of a tag, in the common properties too. Returns nullptr if there is none.
const PropDef *property(const QString &tag, const QString &name);
// The per-child properties, with the parents that they apply to.
const QList<PropDef> &childProperties();

// The attributes that the runtime does not use for this tag, so the property panel doesn't offer them: the style attributes that the
// widget doesn't draw (see "What a tag draws" in docs/RUNTIME_TAGS.md), and the handlers for events that the tag never sends. An
// unknown tag has none. A value that the file already holds for one of them is not removed. The panel lists it as set in the file.
// The `for` of a tooltip or a scroll bar that the runtime would refuse to load, one message for each.
QStringList linkProblems(const Node *root, const QString &screen);
QStringList notUsedBy(const QString &tag);
// The style attributes that a tag draws: a subset of bg, color, radius, border, border-color, shadow, and font.
QStringList drawnStyle(const QString &tag);

// The names of the property groups, in the order that the property grid shows them.
QStringList categories();

}  // namespace Schema
