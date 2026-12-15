// Exports a project as C code for static compilation.
//
// The output is a self-contained folder: the widget tree as C, the scripts
// turned into C, a config.h that holds only the features the project uses, and
// stubs for the functions that only the board can provide.
#pragma once

#include <QStringList>

#include "core/Project.h"

struct StaticExportOptions {
    bool floatScripts = true;       // numbers in scripts are doubles. false: 32-bit integers
    bool exportAssets = true;       // also bake the resources and write the .bin files
    int scriptTimers = -1;          // the number of script timers. -1: from the scripts
};

struct StaticExportReport {
    bool ok = false;
    QStringList errors;
    QStringList warnings;
    QStringList files;              // every file written, relative to outputDir
    QStringList natives;            // the functions that the application must define
    QStringList hooks;              // the handlers that the application must define
    QString outputDir;              // the folder with the C code
};

namespace StaticExporter {

StaticExportReport run(const Project &project, const StaticExportOptions &options = {});

}  // namespace StaticExporter
