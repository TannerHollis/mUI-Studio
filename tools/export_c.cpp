// SPDX-License-Identifier: GPL-3.0-only
// Exports a project as C code, from the command line.
//
//   studio_export_c <project.muiproj>
//
//   studio_export_c --bundle|--split <project.muiproj>
//
// With --bundle it builds the screen bundle instead, and with --split as one file for each section, in the
// project's first memory. It writes the C folder and prints the files, warnings and errors. It needs
// mui_bake next to it, or in the MUI_BAKE environment variable.
#include <QCoreApplication>
#include <QTextStream>

#include "core/BundleBuilder.h"
#include "core/Project.h"
#include "core/StaticExporter.h"

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout), err(stderr);
    QStringList args = app.arguments().mid(1);
    const bool split = args.removeAll(QStringLiteral("--split")) > 0;
    const bool bundle = args.removeAll(QStringLiteral("--bundle")) > 0 || split;
    if (args.isEmpty()) {
        err << "usage: studio_export_c [--bundle|--split] <project.muiproj>\n";
        return 2;
    }
    Project project;
    QString error;
    if (!project.load(args[0], &error)) { err << "error: " << error << "\n"; return 1; }
    if (bundle) {
        if (split && !project.memories.isEmpty()) {
            project.bundle.split = true;
            project.bundle.memory = project.memories.first().name;
        } else if (!project.memories.isEmpty()) {
            project.bundle.memory = project.memories.first().name;
        }
        const BundleReport b = BundleBuilder::run(project);
        for (const QString &w : b.warnings) err << "warning: " << w << "\n";
        for (const QString &e : b.errors) err << "error: " << e << "\n";
        if (!b.ok) return 1;
        out << b.outputDir << "\n";
        return 0;
    }
    StaticExportOptions options;
    const StaticExportReport r = StaticExporter::run(project, options);
    for (const QString &w : r.warnings) err << "warning: " << w << "\n";
    for (const QString &e : r.errors) err << "error: " << e << "\n";
    if (!r.ok) return 1;
    out << r.outputDir << "\n";
    for (const QString &f : r.files) out << "  " << f << "\n";
    return 0;
}
