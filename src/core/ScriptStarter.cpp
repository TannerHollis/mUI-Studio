#include "core/ScriptStarter.h"

#include "core/Project.h"

namespace ScriptStarter {

QString global()
{
    return QStringLiteral(
        "// Global script: variables and functions that more than one screen needs.\n"
        "//\n"
        "// ---- Settings and constants ----\n"
        "//   const int max_level = 10;\n"
        "//\n"
        "// ---- Variables shared by all screens ----\n"
        "// persist keeps a value after power-off, so use it for settings that you save.\n"
        "//   int level = 5;\n"
        "//   persist int brightness = 80;\n"
        "//\n"
        "// ---- Shared functions ----\n"
        "//   int clamp(int v, int lo, int hi) { if (v < lo) { return lo; } if (v > hi) { return hi; } return v; }\n"
        "//\n"
        "// ---- Timers and startup helpers ----\n"
        "// A page change stops every timer, so a screen starts its timers in on_open().\n"
        "// A helper here can start them for it.\n"
        "//   int seconds = 0;\n"
        "//   void count_second() { seconds = seconds + 1; }\n"
        "//   void start_clock() { every(1000, count_second); }\n");
}

QString board()
{
    return QStringLiteral(
        "// Board declarations: the functions that your firmware provides to scripts, and the events that it raises.\n"
        "// Build Bundle and Export C Code write board_api.h and board_api.c from this file (in the bundle folder\n"
        "// of the output folder). You write the board_<name>() functions in board_api.c, and call\n"
        "// board_raise_<name>() from your main loop. A script that calls one of these with other arguments, or\n"
        "// a function that is not declared here, is a build error.\n"
        "//\n"
        "// A function with arguments and a return value:\n"
        "//   board int adc_read(int channel);\n"
        "//\n"
        "// A struct, and a function that takes a list of them (const means that the function only reads it):\n"
        "//   struct Reading { int minute; float celsius; };\n"
        "//   board void store_log(const Reading rows[]);\n"
        "//\n"
        "// An event that your firmware raises. A screen can define a function with the same name:\n"
        "//   event void temperature_changed(float celsius);\n");
}

QString screen()
{
    return QStringLiteral(
        "// Script of this screen. Use the id of an element as a name, such as title->text.\n"
        "// A function that an element names in onclick, onchange, or onchoice is its handler.\n"
        "//\n"
        "// ---- Screen state ----\n"
        "// A variable starts again each time the screen loads. static keeps it while the program runs,\n"
        "// and persist keeps it after power-off.\n"
        "//   int taps = 0;\n"
        "//   static int visits = 0;\n"
        "//\n"
        "// ---- Open and close ----\n"
        "// The screen calls these when it loads and when it unloads.\n"
        "//   void on_open() { title->text = \"Hello\"; }\n"
        "//   void on_close() { visits = visits + 1; }\n"
        "//\n"
        "// ---- Event handlers ----\n"
        "// A handler takes nothing, or the element that sent the event.\n"
        "//   void on_ok(button *self) { taps = taps + 1; }\n"
        "//\n"
        "// ---- Helpers ----\n"
        "// Functions that your handlers call. A script of the same screen, and the global script, can call them too.\n"
        "//   int doubled(int n) { return n * 2; }\n"
        "//\n"
        "// ---- Creating templates ----\n"
        "// template(\"Name\", parent) adds a copy of a template. The build checks the names of its parts.\n"
        "//   void add_row() { Row *r = template(\"Row\", list); r.title.text = \"new\"; }\n");
}

QString templateScript(const QString &name)
{
    return QStringLiteral(
        "// Script of the template %1. It holds functions only, and no variables: keep values in the\n"
        "// script of the screen, or in the global script.\n"
        "// The id of a part names that part of the copy where the event started, and %1 means that copy.\n"
        "// Name a function in the onclick attribute of a part.\n"
        "//\n"
        "// ---- Handlers for the parts ----\n"
        "//   void delete_row(button *self) { %1.remove(); }\n"
        "//   void mark_row() { %1.title.text = \"done\"; }\n").arg(name);
}

QString another()
{
    return QStringLiteral("// More functions. This script shares its scope with the other scripts of the screen.\n");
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
