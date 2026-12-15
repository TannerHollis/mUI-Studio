// Exports a project as C code, from the command line.
//
//   studio_export_c <project.mguiproj> [--int]
//
// It writes the C folder and prints the files, warnings and errors. It needs
// mg_bake next to it, or in the MGUI_BAKE environment variable.
#include <QCoreApplication>
#include <QTextStream>

#include "core/Project.h"
#include "core/StaticExporter.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout), err(stderr);
    const QStringList args = app.arguments().mid(1);
    if (args.isEmpty()) {
        err << "usage: studio_export_c <project.mguiproj> [--int]\n";
        return 2;
    }
    Project project;
    QString error;
    if (!project.load(args[0], &error)) { err << "error: " << error << "\n"; return 1; }
    StaticExportOptions options;
    options.floatScripts = project.floatScripts && !args.contains(QStringLiteral("--int"));
    const StaticExportReport r = StaticExporter::run(project, options);
    for (const QString &w : r.warnings) err << "warning: " << w << "\n";
    for (const QString &e : r.errors) err << "error: " << e << "\n";
    if (!r.ok) return 1;
    out << r.outputDir << "\n";
    for (const QString &f : r.files) out << "  " << f << "\n";
    return 0;
}
