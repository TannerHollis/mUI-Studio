// Turns the scripts of a project into C.
//
// Each screen has its own scripts, and its own names, because the runtime
// starts every page with a clean script state. The output calls a small support
// layer (templates/muis.h and muis.c). Nothing is interpreted on the device.
#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace TsToC {

// One script and where it came from.
struct ScriptSource {
    QString screen;             // the screen that the script belongs to
    QString text;
    QString file;               // for messages
    int firstLine = 1;          // the line where the script starts in its file
};

// An element that a script can name, and the C variable that holds its pointer.
struct ElementId {
    QString id;
    QString symbol;
    QString tag;                // the element's tag, when the caller knows it
};

// A fragment of XML that a script adds to the screen with append() or add(). The exporter writes a C function
// named `symbol` that builds it.
struct Template {
    QString screen;
    QString symbol;             // ui_tpl_<screen>_<n>
    QString xml;
    int line = 0;
};

// What `generate()` made. If `errors` isn't empty, `code` and `header` aren't complete.
struct Result {
    bool ok = false;
    QStringList errors;                     // "file:line: message"
    QStringList warnings;
    QString code;                           // ui_script.c
    QString header;                         // ui_script.h
    QHash<QString, QHash<QString, int>> functions;   // by screen: function name -> number of parameters
    QStringList natives;                    // the C functions that the application defines, from call("name")
    QSet<QString> features;                 // "timers", "anim", "nav", "natives", "on"
    QList<Template> templates;
    QHash<QString, QList<ElementId>> templateIds;   // the ids that templates add, by screen
    int bindings = 0;                       // the most `bind` statements in one screen
    int onHandlers = 0;                     // the most `on` statements in one screen
};

// `screens` lists every screen in order, so that each gets a script, even an
// empty one. `ids` lists the elements of each screen.
// Turns the scripts into C. It has no state, so it may run on any thread, and the editor runs it on every change.
Result generate(const QList<ScriptSource> &sources, const QStringList &screens, const QHash<QString, QList<ElementId>> &ids);

// Turns a name into one that is safe in C.
QString cIdent(const QString &name);
// The name of the script object of a screen, `ui_script_<screen>`.
QString scriptSymbol(const QString &screen);
// The name of the C function that `call("name")` runs, `ui_native_<name>`.
QString nativeName(const QString &name);

}  // namespace TsToC
