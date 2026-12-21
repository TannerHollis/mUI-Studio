// SPDX-License-Identifier: GPL-3.0-only
// The comments that a new script starts with. They say what goes where, in sections, and they define
// nothing: every line is a comment, and the lines that start with "//   " are examples that compile when you
// remove the two slashes.
#pragma once

#include <QString>

namespace ScriptStarter {

// The global script (global.muis).
QString global();
// The board declarations (board.muis).
QString board();
// The first script of a screen.
QString screen();
// The first script of the template `name`.
QString templateScript(const QString &name);
// A script that a screen or a template has next to another one.
QString another();
// The text for a new script in the document at `path`: a screen, or a template when the path is a template key.
// `first` is false if the document has a script already.
QString forDocument(const QString &path, bool first);

// True if `text` has anything but comments and white space. A script of comments only adds nothing to a build.
bool hasCode(const QString &text);

}  // namespace ScriptStarter
