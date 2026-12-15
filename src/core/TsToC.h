// Turns the scripts of a project into C.
//
// Each screen has its own scripts, and its own names, because the runtime
// starts every page with a clean script state. The output calls a small support
// layer (templates/mgs.h and mgs.c). Nothing is interpreted on the device.
#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace TsToC {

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
};

struct Result {
    bool ok = false;
    QStringList errors;                     // "file:line: message"
    QStringList warnings;
    QString code;                           // ui_script.c
    QString header;                         // ui_script.h
    QHash<QString, QHash<QString, int>> functions;   // by screen: function name -> number of parameters
    QStringList natives;                    // the C functions that the application defines, from call("name")
    QSet<QString> features;                 // "timers", "anim", "nav", "natives"
};

// `screens` lists every screen in order, so that each gets a script, even an
// empty one. `ids` lists the elements of each screen.
Result generate(const QList<ScriptSource> &sources, const QStringList &screens, const QHash<QString, QList<ElementId>> &ids);

QString cIdent(const QString &name);                // a name that is safe in C
QString scriptSymbol(const QString &screen);        // ui_script_<screen>
QString nativeName(const QString &name);            // ui_native_<name>

}  // namespace TsToC
