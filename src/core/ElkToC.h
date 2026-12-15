// Turns Elk scripts into C.
//
// The output calls a small support layer (templates/mgs.h and mgs.c) for
// values, strings, element properties, timers and navigation. Nothing is
// interpreted on the device.
#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

namespace ElkToC {

struct ScriptSource {
    QString screen;             // the screen that the script belongs to
    QString text;
    int firstLine = 1;          // the line where the script starts in its file, for messages
    QString file;
};

struct Result {
    bool ok = false;
    QStringList errors;         // "file:line: message"
    QStringList warnings;
    QString code;               // the contents of ui_script.c
    QString header;             // the contents of ui_script.h
    QStringList functions;      // script functions that elements and timers can name
    QStringList natives;        // functions that the firmware must define, from call("name")
    QSet<QString> features;     // "timers", "anim", "nav", "natives", "get", "set"
};

// Transpiles every script of a project. The functions and variables are shared
// by all screens, as they are in the interpreter. `screens` lists every screen
// name, in order, so that each gets an init function even without a script.
Result generate(const QList<ScriptSource> &sources, const QStringList &screens, bool floatNumbers);

// The C name of the function that a script function's name maps to.
QString wrapperName(const QString &function);
QString nativeName(const QString &name);        // ui_native_<name>
QString initName(const QString &screen);        // ui_script_init_<screen>

}  // namespace ElkToC
