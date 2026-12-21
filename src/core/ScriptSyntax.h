// SPDX-License-Identifier: GPL-3.0-only
// Splits a line of script into the spans that an editor colors.
//
// The words are those of the compiler of muis (`rt/sc`).
#pragma once

#include <QList>
#include <QSet>
#include <QString>

namespace ScriptSyntax {

// The kinds of span that the editor colors differently.
enum class Kind {
    Keyword,        // int, void, if
    Builtin,        // a function or method that the language provides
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

// The spans of one line, in order. Words that aren't in any group get no span. `ids` is the set of element ids on
// the screen. `inComment` says whether the line starts inside a block comment, and
// becomes whether the next line does. The words of that language are the compiler's (`rt/sc`).
QList<Span> highlightTypedLine(const QString &line, const QSet<QString> &ids, bool &inComment);

}  // namespace ScriptSyntax
