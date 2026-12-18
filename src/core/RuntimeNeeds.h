#pragma once

#include <QStringList>

class Project;

// What the firmware needs for the screens and templates of a project. The implementer chooses what the runtime
// includes, with the tags that the firmware registers and the MUI_* switches that it defines. This lists what the
// project uses, so that the choice is not a guess, and a missing tag is not a load error on the device.
struct RuntimeNeeds {
    QStringList tags;           // the `mui_rt_tag_*` objects to register, in the order of the library's list
    QStringList features;       // the switches to leave on, such as "MUI_RT_SCRIPTS"
    bool usesFloat = false;     // a script has a `float`

    // Lines to show in a build report.
    QStringList describe() const;
};

namespace RuntimeNeedsOf {

// Reads every screen and template of `project`. A screen with bad XML is skipped: its own check says what is wrong.
RuntimeNeeds scan(const Project &project);

}  // namespace RuntimeNeedsOf
