// SPDX-License-Identifier: GPL-3.0-only
// Builds the screen bundle of a project: the screens, fonts, and images, found by name on the device.
//
// The `bundle/bin` folder of the output folder gets `ui.bin`, or one file for each section, and `ui_bundle.h` with the
// addresses. The `bundle/c` folder gets the same content as `const` arrays, for a program that keeps it in its own
// memory. For the format, see docs/SCREEN_BUNDLE_DESIGN.md.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "core/Project.h"

// One block of the bundle, and where the binary output puts it.
struct BundleBlock {
    QString name;               // "ui", "table", "screens", "scripts", "fonts", or "images"
    QString file;               // the .bin, relative to the output folder of the report
    QString memory;             // empty if the project doesn't say where it goes
    quint32 address = 0;
    quint32 size = 0;
};

// What `BundleBuilder::run()` did.
struct BundleReport {
    bool ok = false;
    QStringList errors;
    QStringList warnings;
    QStringList files;          // every file written, relative to outputDir
    QList<BundleBlock> blocks;
    QString outputDir;          // the `bundle` folder
    QStringList needs;          // what the firmware must register and define, from RuntimeNeeds::describe()
};

namespace BundleBuilder {

// Bakes the resources and writes the bundle. It reads the screens from their files, and blocks the calling thread while
// it bakes. Nothing is written if there is an error.
BundleReport run(const Project &project);

}  // namespace BundleBuilder
