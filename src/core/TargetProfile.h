// SPDX-License-Identifier: GPL-3.0-only
// What a project's board supports. The designer is kept inside it: the Toolbox, the Inspector, the script editor, and the
// build all refuse what is off. Everything is on unless the profile turns it off, so an older project is "Full".
//
// The widgets and the switches are the rows of the runtime's tables (mui_rt_target_tags() and mui_rt_target_switches()),
// so there is one list, and it is the runtime's. This is a contract for the designer. It does not write the firmware's
// list of tags.
#pragma once

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QtGlobal>
#include <QStringList>

class Project;

// What a person chooses. Only what is off is stored, and the limits that are set.
struct TargetProfile {
    QString preset;                         // "minimal", "standard", "full", or "" for a profile that was edited by hand
    QSet<QString> offTags;                  // element names, such as "chart"
    QSet<QString> offSwitches;              // such as "MUI_CFG_SHADOW"
    QMap<QString, int> limits;              // "screens", "flash", ... : a limit that is set
    // Where each feature's memory comes from. A profile of the runtime sets the five features, and a feature that you set
    // yourself ("static" or "alloc") overrides it. A size that you set is in bytes; with none, the build report computes it.
    QString memProfile = QStringLiteral("standard");     // "standard", "constrained", or "dynamic"
    QMap<QString, QString> memMode;                      // feature -> "static" or "alloc"
    QMap<QString, int> memSize;                          // feature -> bytes
    QString legacyMemory;                                // set when an old project's Pool, Heap, or Arena mode was read; not saved

    bool isFull() const { return offTags.isEmpty() && offSwitches.isEmpty() && limits.isEmpty(); }
    bool operator==(const TargetProfile &o) const { return preset == o.preset && offTags == o.offTags && offSwitches == o.offSwitches && limits == o.limits && memProfile == o.memProfile && memMode == o.memMode && memSize == o.memSize; }
};

namespace Targets {

// The presets, in the order of the menu. They are the runtime's (mui_rt_target_presets()), with the sizes that it measured.
struct Preset {
    QString name, title, about;     // `name` is the key in the file, in lower case
    bool engine = true;             // has the script engine
    quint32 flash = 0, ram = 0;     // measured by the runtime on a Cortex-M0+ at -Os, without the memory blocks
};
QList<Preset> presets();
// The profile of a preset. An unknown name gives Full.
TargetProfile preset(const QString &name);

// What is off once what depends on it is off too, as names: a tag is its element name, a switch its macro. `noFloat` is
// MUI_SC_FLOAT off.
QSet<QString> effectiveOff(const TargetProfile &profile, bool noFloat);
// The memory profiles of the runtime (mui_rt_target_mem_profiles()), the default first, and the five features.
struct MemProfile {
    QString key, title, about, macro;
    QMap<QString, bool> alloc;     // feature -> allocated
};
QList<MemProfile> memProfiles();
struct MemFeature {
    QString key, title, macro, holds;
    int defaultSize = 0;
};
QList<MemFeature> memFeatures();         // screen, image, display, storage, script
bool memAlloc(const TargetProfile &profile, const QString &feature);
int memSizeSet(const TargetProfile &profile, const QString &feature);     // 0 if you have not set it
// What an old project's memory mode becomes: "static" is constrained, "pool" is standard, and "heap" is dynamic.
QString profileOfLegacyMemory(const QString &mode);

// Gives the screen compiler (mui_bundle_set_profile) this project's profile for as long as it lives, so that Studio and
// the mui_screen tool apply one rule. Compiling then fails at the first element that the firmware would refuse, with its
// line. A full profile sets nothing. `error` is not empty if the compiler refused the profile.
class CompilerProfile {
public:
    CompilerProfile(const TargetProfile &profile, bool noFloat);
    ~CompilerProfile();
    CompilerProfile(const CompilerProfile &) = delete;
    CompilerProfile &operator=(const CompilerProfile &) = delete;
    QString error;
    QByteArray off;                 // the switches, separated by spaces, as given to the compiler
};

bool tagAllowed(const TargetProfile &profile, const QString &tag);
bool switchAllowed(const TargetProfile &profile, const QString &macro, bool noFloat = false);

// Why a tag or a switch is off, in a sentence for a tooltip, or an empty string if it is on.
QString whyTagOff(const TargetProfile &profile, const QString &tag);
QString whySwitchOff(const TargetProfile &profile, const QString &macro, bool noFloat = false);

// The flash that the profile's off items save together, from the runtime's table. Items that share code save a bit less
// than this, so it is an estimate.
int savedFlash(const TargetProfile &profile, bool noFloat);

// Turns `name` (a tag or a switch) on or off. Turning a switch off turns off what needs it. Turning one on turns on what
// it needs. Returns the new profile.
TargetProfile withTag(const TargetProfile &profile, const QString &tag, bool on);
TargetProfile withSwitch(const TargetProfile &profile, const QString &macro, bool on);

// One row of the checklist: a widget or a switch, with the words for it.
struct Item {
    QString key;            // the element name of a widget, or the macro of a switch
    bool isTag = false;
    QString group;          // "Widgets", "Drawing", "Runtime", or "Scripts"
    QString about;          // what it gives, in a phrase
    int flash = 0;          // bytes of flash that leaving it out saves alone
};
// Every row, in the order of the runtime's tables, without the root element.
QList<Item> items();

// What a firmware's own configuration says. `text` is a config header (`#define MUI_USE_CHART 0`), a list of compiler
// options (`-DMUI_SC_FLOAT=0`), or a report with lines such as `MUI_CFG_SHADOW = 0`. A switch or widget that is set to 0 is
// off, and one that is not mentioned is on. It only reads: nothing is written to the firmware.
struct Imported {
    TargetProfile profile;
    bool noFloat = false;
    int found = 0;              // the MUI_* names that it knows, set or not
    QStringList unknown;        // MUI_* names it set that are not in the runtime's tables
};
Imported fromFirmware(const QString &text);

// One limit of the runtime that a profile can record, from the runtime's table (mui_rt_target_limits()). The key is its
// macro, or its name when it has none. A limit that Studio can check in a screen is enforced when the profile sets it.
struct LimitRow {
    QString key, group, name, over;
    int defaultValue = 0;       // 0 for a value that only the firmware gives
    int check = 0;              // MUI_RT_CHECK_RUN, _SCREEN, _SCRIPT, or _PROJECT
    bool enforced = false;      // Studio checks it in the build
    int cost = 0;               // MUI_RT_COST_NONE, _STATIC, _STACK, or _MEMORY: where one more unit takes RAM
    int each = 0;               // the bytes of RAM of one more unit on a 32-bit board
};
// The RAM that the limits that are set give back, against the defaults, on a 32-bit board.
int limitRamSaved(const TargetProfile &profile);
QList<LimitRow> limitRows();

// A place where a project uses what the profile turned off.
struct Violation {
    QString screen;         // the screen or template key, or "" for the project
    QString what;           // the tag or switch
    QString text;           // a sentence
};
// What `project` uses that its profile turns off, and where it goes over a limit ("screens", "elements" per screen). It
// changes nothing. A screen with bad XML is skipped.
QList<Violation> violations(const Project &project);
// The same for a profile that is not saved yet, such as the one in the Target page.
QList<Violation> violations(const Project &project, const TargetProfile &profile, bool noFloat);

// The `MUI_RT_SCRIPT_*` bits of the script features that the profile turns off, for the script compiler's `without`. The
// compiler then fails the first use of one, at its line. `noFloat` is MUI_SC_FLOAT off.
quint16 scriptWithout(const TargetProfile &profile, bool noFloat);

// The switch that an attribute of an element needs, such as "MUI_CFG_SHADOW" for `shadow`, or "" for one that every build has.
QString switchOfAttribute(const QString &attribute);
// False when the attribute needs a switch that the profile turns off.
bool attributeAllowed(const TargetProfile &profile, const QString &attribute, bool noFloat = false);

// Lines for a build report: the profile, what it saves, and that the project is inside it. Empty for a Full profile.
QStringList describe(const Project &project);

}  // namespace Targets
