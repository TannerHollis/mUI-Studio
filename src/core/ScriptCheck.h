// SPDX-License-Identifier: GPL-3.0-only
// Checks one script as the user types, with the same transpiler that the C
// export uses, so the editor reports what the export would.
//
// A problem is either a mistake in the script, or a feature that the runtime
// has but the static C export doesn't, such as `bind`. The second kind is only
// a problem if you export C, so the editor shows it as a warning.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "core/ScriptIntel.h"

class Project;

namespace ScriptCheck {

struct Problem {
    int line = 1;               // counting from 1
    QString message;
    bool exportOnly = false;    // fine for the runtime, but the C export refuses it
    int column = 0;             // counting characters from 1, or 0 to mark the whole line
    int length = 0;             // in characters
    int block = 0;              // the index of the <script> block, or kBoard
    bool warning = false;       // the script still compiles
};

// The `block` of a problem that is in the board declarations.
constexpr int kBoard = -1;

// One <script> block in the typed script language.
struct TypedBlock {
    QString text;
    int firstLine = 1;          // the number that a problem gives the first line of `text`
    int screen = 0;             // 0 for the root script, or a number for the scripts of one screen
    QByteArray templateName;        // for the script of a template, and `screen` is 0
};
// The parts of each template of a project, for completion: template name -> (id -> tag).
QHash<QString, QHash<QString, QString>> templateParts(const Project &project);
// The name and the markup of each template.
using TemplateText = QList<QPair<QByteArray, QByteArray>>;

// Checks the typed script language (docs/SCRIPT_LANGUAGE_DESIGN.md) with its own compiler. The blocks are one
// program, and the ones with one screen number share a scope. `board` holds the `board` declarations and can be empty.
// compiler knows the elements of the screens in `screenXml`, by screen number, so that a script can use an `id` as a name.
// `without` has the `MUI_RT_SCRIPT_*` bits of the features that the firmware leaves out: the first use is an error.
// With `assets`, the names of the data assets, `asset()` with another name is a mistake.
QList<Problem> checkTyped(const QList<TypedBlock> &blocks, const QString &board = {}, const QHash<int, QByteArray> &screenXml = {},
                          const QList<QByteArray> *assets = nullptr,
                          const TemplateText &templates = {}, bool noFloat = false, quint16 without = 0);

// What the same program declares, for completion. It lists what it can of a source with mistakes.
QList<ScriptIntel::Scope::Name> typedNames(const QList<TypedBlock> &blocks, const QString &board = {},
                                           const QHash<int, QByteArray> &screenXml = {},
                                           const TemplateText &templates = {}, bool noFloat = false, quint16 without = 0);

}  // namespace ScriptCheck
