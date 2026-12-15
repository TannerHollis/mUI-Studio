// Exports a project as C code for static compilation.
//
// The output is a self-contained folder: the widget tree as C, the scripts
// turned into C, a config.h that holds only the features the project uses, and
// stubs for the functions that only the board can provide.
#pragma once

#include <QStringList>

#include "core/Project.h"

// What the static export does besides the code.
struct StaticExportOptions {
    bool exportAssets = true;       // also bake the resources and write the .bin files
    int scriptTimers = -1;          // the number of script timers. -1: from the scripts
};

// What `StaticExporter::run()` did.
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

// Writes the C code of every screen to the `c` folder of the output folder. It reads the screens from their files, and
// blocks the calling thread while it bakes assets. Studio calls it from the GUI thread. The report says what went
// wrong, and nothing is written if a screen has an error.
StaticExportReport run(const Project &project, const StaticExportOptions &options = {});

}  // namespace StaticExporter
