// Turns Elk scripts into C, from the command line.
//
//   studio_elkc <out-dir> [--float] <screen>=<script-file>...
//
// The scripts are plain Elk text. It writes ui_script.c and ui_script.h to the
// output directory, and prints errors and warnings to standard error.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTextStream>

#include "core/ElkToC.h"

static bool write(const QString &path, const QString &text)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream err(stderr);
    const QStringList args = app.arguments().mid(1);
    if (args.size() < 2) {
        err << "usage: studio_elkc <out-dir> [--float] <screen>=<script-file>...\n";
        return 2;
    }
    bool useFloat = false;
    QList<ElkToC::ScriptSource> sources;
    QStringList screens;
    for (const QString &a : args.mid(1)) {
        if (a == QLatin1String("--float")) { useFloat = true; continue; }
        const int eq = a.indexOf(QLatin1Char('='));
        if (eq < 1) { err << "expected <screen>=<file>: " << a << "\n"; return 2; }
        QFile f(a.mid(eq + 1));
        if (!f.open(QIODevice::ReadOnly)) { err << "can't read " << a.mid(eq + 1) << "\n"; return 1; }
        ElkToC::ScriptSource s;
        s.screen = a.left(eq);
        s.file = a.mid(eq + 1);
        s.text = QString::fromUtf8(f.readAll());
        sources.append(s);
        if (!screens.contains(s.screen)) screens << s.screen;
    }
    const ElkToC::Result r = ElkToC::generate(sources, screens, useFloat);
    for (const QString &w : r.warnings) err << "warning: " << w << "\n";
    for (const QString &e : r.errors) err << "error: " << e << "\n";
    if (!r.ok) return 1;
    QDir().mkpath(args[0]);
    if (!write(args[0] + "/ui_script.c", r.code) || !write(args[0] + "/ui_script.h", r.header)) {
        err << "can't write to " << args[0] << "\n";
        return 1;
    }
    return 0;
}
