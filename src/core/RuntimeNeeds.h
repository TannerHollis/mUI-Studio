// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

class Project;

// What the firmware needs for the screens and templates of a project. The implementer chooses what the runtime
// includes, with the tags that the firmware registers and the MUI_* switches that it defines. This lists what the
// project uses, so that the choice is not a guess, and a missing tag is not a load error on the device.
struct RuntimeNeeds {
    QStringList tags;           // the `mui_rt_tag_*` objects to register, in the order of the library's list
    QStringList features;       // the switches to leave on, such as "MUI_RT_SCRIPTS", with the ones that they need
    QHash<QString, int> flash;  // bytes of flash that leaving out each switch or tag saves alone, from the runtime's tables
    QStringList limits;         // limits that the project exceeds, such as "MUI_RT_ITEMS_MAX: 40, the default is 32"
    bool usesFloat = false;     // a script has a `float`

    // Lines to show in a build report.
    QStringList describe() const;
};

namespace RuntimeNeedsOf {

// Reads every screen and template of `project`. A screen with bad XML is skipped: its own check says what is wrong.
// The screens say what they use in the header of their compiled form. `scriptImage` is the compiled script image,
// which says the same of the scripts. Without it, a scan of the script text stands in.
// With `onlyKey`, only that screen or template.
RuntimeNeeds scan(const Project &project, const QByteArray &scriptImage = {}, const QString &onlyKey = {});

}  // namespace RuntimeNeedsOf
