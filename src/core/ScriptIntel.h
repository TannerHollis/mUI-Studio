// What an editor needs to know about a script to help the person who writes it:
// what can follow the cursor, the signature of the call that the cursor is in,
// and a line of help for a word.
//
// The language data, which is keywords, functions, methods, and events, comes
// from `mui_rt_lang.h`. The members of each element come from `mui_rt_schema.h`.
// Nothing here keeps a list of its own, so a word that the runtime learns is
// offered without a change.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// The functions here keep no state, so any thread may call them. The editor calls them from the GUI thread on each key.
namespace ScriptIntel {

// What the screen has, as the editor knows it.
struct Scope {
    QHash<QString, QString> elements;       // id -> tag
    // A name that a script in the typed language declares, as the compiler lists it.
    struct Name {
        QString name;
        QString type;               // "int", or "float mean(const int v[])"
        QString function;           // the function that a parameter or a local belongs to, or empty
        bool isFunction = false;
    };
    QList<Name> names;                      // of a script in the typed language: what it declares
    QStringList assets;                     // the names of the data assets
    QHash<QString, QHash<QString, QString>> templates;    // name -> the id and tag of each part
};

// What an entry in the completion list is, which decides its icon and its order.
enum class ItemKind { Keyword, Function, Method, Member, Element, Variable, Event, Constant };

// One entry of the completion list.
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
        AssetName,              // the name in `asset("`, inside the string
    } kind = None;
    QString prefix;             // what you typed of the name
    int prefixStart = 0;        // where it starts in the text
    QString base;               // for a Member, the word before the dot
    bool statementStart = false;        // the line holds only `base.name`, so you may be assigning to it
    bool handlerEvent = false;          // `on base.` takes an event
};

// Looks at the text before `position` and says what kind of word you are typing.
Context contextAt(const QString &text, int position);

// What can complete the word at the cursor, best first.
QList<Item> complete(const QString &text, int position, const Scope &scope);

// The same as `contextAt()` and `complete()`, for the typed script language. It knows its comments, its `->`, and the
// members of each element.
Context typedContextAt(const QString &text, int position);
QList<Item> completeTyped(const QString &text, int position, const Scope &scope);

// The call that the cursor is inside.
// A call that the cursor is inside, for the signature hint.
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

// Finds the call that `position` is inside. `valid` is false if it is in none, or in a call that the language doesn't have.
Call callAt(const QString &text, int position);

// The same for the typed script language. It knows the language's own functions and element methods, and the
// functions and board functions that `scope.names` lists.
Call callAtTyped(const QString &text, int position, const Scope &scope);

// "set(element, member, value)", with optional parameters in brackets.
QString signatureText(const Call &call);

// Help for a word: a title and a sentence.
struct Help {
    QString title;
    QString doc;
    bool isEmpty() const { return title.isEmpty(); }
};

// Help for the word at `position`. Empty if there is none.
Help helpAt(const QString &text, int position, const Scope &scope);

// The names of the functions that the script declares with `func`, sorted. The property panel offers them for event handlers.
QStringList functionNames(const QString &script);

}  // namespace ScriptIntel
