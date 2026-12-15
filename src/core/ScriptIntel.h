// What an editor needs to know about a script to help the person who writes it:
// what can follow the cursor, the signature of the call that the cursor is in,
// and a line of help for a word.
//
// The language data, which is keywords, functions, methods, and events, comes
// from `mg_rt_lang.h`. The members of each element come from `mg_rt_schema.h`.
// Nothing here keeps a list of its own, so a word that the runtime learns is
// offered without a change.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace ScriptIntel {

// What the screen has, as the editor knows it.
struct Scope {
    QHash<QString, QString> elements;       // id -> tag
};

enum class ItemKind { Keyword, Function, Method, Member, Element, Variable, Event, Constant };

struct Item {
    QString label;
    QString insert;             // what replaces the typed word. It ends in "()" for a call.
    int caretBack = 0;          // how far back from the end of `insert` to put the cursor
    QString detail;             // a short note for the list, such as "number" or "read-only"
    QString doc;                // a sentence or two
    ItemKind kind = ItemKind::Keyword;
    bool runtimeOnly = false;   // the static C export can't do it
};

// What is under the cursor.
struct Context {
    enum Kind {
        None,                   // in a comment or a string, where nothing is offered
        Word,                   // a name, which may be empty
        Member,                 // a name after a dot
        FindId,                 // the id in `find("`, inside the string
    } kind = None;
    QString prefix;             // what you typed of the name
    int prefixStart = 0;        // where it starts in the text
    QString base;               // for a Member, the word before the dot
    bool statementStart = false;        // the line holds only `base.name`, so you may be assigning to it
    bool handlerEvent = false;          // `on base.` takes an event
};

Context contextAt(const QString &text, int position);

// What can complete the word at the cursor, best first.
QList<Item> complete(const QString &text, int position, const Scope &scope);

// The call that the cursor is inside.
struct Call {
    bool valid = false;
    QString name;
    QString base;               // for `bar.show(`, "bar"
    int argument = 0;           // which argument the cursor is in, from 0
    QStringList parameters;     // as written, such as "ms" or "[ease]"
    QString result;             // "number", "text", and so on, or empty
    QString doc;
    bool runtimeOnly = false;
};

Call callAt(const QString &text, int position);

// "set(element, member, value)", with optional parameters in brackets.
QString signatureText(const Call &call);

// Help for the word at `position`: a title and a sentence. Empty if there is none.
struct Help {
    QString title;
    QString doc;
    bool isEmpty() const { return title.isEmpty(); }
};

Help helpAt(const QString &text, int position, const Scope &scope);

}  // namespace ScriptIntel
