// Splits a line of script into the spans that an editor colors.
//
// The language data, which is the keywords, the functions, the methods and the
// events, comes from the table in the runtime (`mui_rt_lang.h`), so a word that
// the runtime learns shows up here without a change.
#pragma once

#include <QList>
#include <QSet>
#include <QString>

namespace ScriptSyntax {

// The kinds of span that the editor colors differently.
enum class Kind {
    Keyword,        // var, func, if
    Builtin,        // a function or method that the language provides, and CLICK
    String,
    Number,
    Comment,
    Element,        // the id of an element on the open screen
    Member,         // a word after a dot that isn't a method
};

// A run of characters in a line, and what it is.
struct Span {
    int start = 0;
    int length = 0;
    Kind kind = Kind::Keyword;
    bool operator==(const Span &o) const { return start == o.start && length == o.length && kind == o.kind; }
};

// The spans of one line, in order. Words that aren't in any group get no span.
// `ids` is the set of element ids on the screen.
QList<Span> highlightLine(const QString &line, const QSet<QString> &ids);

// The same for the typed script language. `inComment` says whether the line starts inside a block comment, and
// becomes whether the next line does. The words of that language are the compiler's (`rt/sc`).
QList<Span> highlightTypedLine(const QString &line, const QSet<QString> &ids, bool &inComment);

// True if the language has a keyword with this name.
bool isKeyword(const QString &word);
// True if the language has a function with this name, such as `find`.
bool isFunction(const QString &word);
// True if the language has an element method with this name, such as `show`.
bool isMethod(const QString &word);
// True if it is an event constant, such as `CLICK`.
bool isEventConstant(const QString &word);

}  // namespace ScriptSyntax
