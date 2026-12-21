// SPDX-License-Identifier: GPL-3.0-only
// The text that this file writes into a user's project is also offered under Apache-2.0 (see templates/README.md).
#include "core/ScriptStarter.h"

#include "core/Project.h"

namespace ScriptStarter {

namespace {

// A banner with the name of a section, then one line about what goes there and at most one example. Two blank
// lines follow, for your code. Every starter has the same width and the same form.
const QString kBar = QStringLiteral("//==============================================================\n");

QString section(const QString &title, const QString &about, const QString &example = QString())
{
    QString out = kBar + QStringLiteral("// ") + title + QLatin1Char('\n') + kBar + QStringLiteral("// ") + about + QLatin1Char('\n');
    if (!example.isEmpty()) out += QStringLiteral("//   ") + example + QLatin1Char('\n');
    return out + QStringLiteral("\n\n");
}

}  // namespace

QString global()
{
    return QStringLiteral("// Global script: shared by every screen.\n\n")
        + section(QStringLiteral("Constants and settings"), QStringLiteral("Values that do not change."),
                  QStringLiteral("const int max_level = 10;"))
        + section(QStringLiteral("Shared variables"), QStringLiteral("Values that more than one screen reads. persist keeps one after power-off."),
                  QStringLiteral("persist int brightness = 80;"))
        + section(QStringLiteral("Shared functions"), QStringLiteral("Functions that any script can call."),
                  QStringLiteral("int clamp(int v, int lo, int hi) { if (v < lo) { return lo; } if (v > hi) { return hi; } return v; }"))
        + section(QStringLiteral("Startup and timers"),
                  QStringLiteral("A page change stops every timer, so a screen starts its timers in on_open(). A helper here can do it."),
                  QStringLiteral("void tick() { } void start_clock() { every(1000, tick); }"));
}

QString board()
{
    return QStringLiteral("// Board declarations: what your firmware provides. Build writes board_api.h and board_api.c from them,\n"
                          "// for you to fill in. A call that does not match a declaration is a build error.\n\n")
        + section(QStringLiteral("Structs"), QStringLiteral("Types that a function or an event takes."),
                  QStringLiteral("struct Reading { int minute; float celsius; };"))
        + section(QStringLiteral("Board functions"), QStringLiteral("Scripts call these. You write board_<name>() in C."),
                  QStringLiteral("board int adc_read(int channel);"))
        + section(QStringLiteral("Events"), QStringLiteral("Your firmware raises these with board_raise_<name>(). A screen can define a function with the same name."),
                  QStringLiteral("event void temperature_changed(float celsius);"));
}

QString screen()
{
    return QStringLiteral("// Script of this screen. Use the id of an element as a name, such as title->text.\n\n")
        + section(QStringLiteral("Screen state"), QStringLiteral("Starts again each time the screen loads. static keeps a value while the program runs."),
                  QStringLiteral("int taps = 0;"))
        + section(QStringLiteral("Open and close"), QStringLiteral("on_open() runs when the screen loads, and on_close() when it unloads."),
                  QStringLiteral("void on_open() { title->text = \"Hello\"; }"))
        + section(QStringLiteral("Event handlers"), QStringLiteral("Name one in the onclick, onchange, or onchoice of an element. It takes nothing, or the element."),
                  QStringLiteral("void on_ok(button *self) { taps = taps + 1; }"))
        + section(QStringLiteral("Helpers"), QStringLiteral("Functions that your handlers call."),
                  QStringLiteral("int doubled(int n) { return n * 2; }"))
        + section(QStringLiteral("Templates"), QStringLiteral("template(\"Name\", parent) adds a copy. The build checks the names of its parts."),
                  QStringLiteral("void add_row() { Row *r = template(\"Row\", list); r.title.text = \"new\"; }"));
}

QString templateScript(const QString &name)
{
    return QStringLiteral("// Script of the template %1.\n\n").arg(name)
        + section(QStringLiteral("Parts and handlers"),
                  QStringLiteral("Functions only, and no variables. The id of a part names that part of the copy where the event started, and %1 means that copy.").arg(name),
                  QStringLiteral("void delete_row(button *self) { %1.remove(); }").arg(name));
}

QString another()
{
    return QStringLiteral("// More functions. This script shares its scope with the other scripts of the screen.\n\n\n");
}

QString forDocument(const QString &path, bool first)
{
    if (!first) return another();
    return Project::isTemplate(path) ? templateScript(Project::templateName(path)) : screen();
}

bool hasCode(const QString &text)
{
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isSpace()) continue;
        if (c == QLatin1Char('/') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('/')) {
            while (i < text.size() && text.at(i) != QLatin1Char('\n')) ++i;
            continue;
        }
        if (c == QLatin1Char('/') && i + 1 < text.size() && text.at(i + 1) == QLatin1Char('*')) {
            const int end = text.indexOf(QLatin1String("*/"), i + 2);
            if (end < 0) return false;
            i = end + 1;
            continue;
        }
        return true;
    }
    return false;
}

}  // namespace ScriptStarter
