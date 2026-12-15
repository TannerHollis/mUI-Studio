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

class Project;

namespace ScriptCheck {

struct Problem {
    int line = 1;               // counting from 1
    QString message;
    bool exportOnly = false;    // fine for the runtime, but the C export refuses it
};

// Checks a script. `ids` are the ids of the elements on the screen. `otherScreens` is what `idsOfOtherScreens()`
// returned, and it lets the check tell an id on another screen from an id that no screen has. A problem comes with one
// line, so a script with two problems on a line gives two entries. Every call runs the transpiler, so call it from the
// GUI thread after the user stops typing.
QList<Problem> check(const QString &script, const QStringList &ids,
                    const QHash<QString, QString> &otherScreens = {});

// The ids of the elements of the other screens of the project, as id -> screen name. It reads the saved files and
// remembers what it read until a file changes. `currentPath` is the screen that you are editing, which it skips.
QHash<QString, QString> idsOfOtherScreens(const Project &project, const QString &currentPath);

}  // namespace ScriptCheck
