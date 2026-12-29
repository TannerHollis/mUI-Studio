// SPDX-License-Identifier: GPL-3.0-only
// Bakes a project's resources and places them in the project's memories.
//
// For each resource it runs `mui_bake`. For each memory it packs that memory's
// resources into one .bin, to be programmed at the memory's base address, then
// writes `assets.h` with the address and size of every resource.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "core/Project.h"

// One font or image, as the export placed it in a memory.
struct PlacedAsset {
    QString name;
    QString memory;
    quint32 address = 0;
    quint32 size = 0;
};

// How full one memory is after an export.
struct MemoryUse {
    QString name;
    quint32 base = 0;
    quint32 capacity = 0;
    quint32 used = 0;               // up to the end of the last asset
    QString binPath;
    bool overflow() const { return used > capacity; }
};

// What `Exporter::run()` did: whether it worked, what went wrong, and where everything is.
struct ExportReport {
    bool ok = false;
    QStringList log;                // what happened, in order
    QStringList errors;
    QStringList warnings;
    QList<PlacedAsset> assets;
    QList<MemoryUse> memories;
    QString headerPath;
    QString outputDir;
};

namespace Exporter {

// The program that bakes: Studio itself, which runs the baker when it starts with the private flag (see core/BakerHook.cpp), or
// the program in `MUI_BAKE`, which the build uses.
QString bakerPath();

// What goes before the arguments of the baker: the private flag, unless `MUI_BAKE` names another program.
QStringList bakerPrefix();

// The arguments that bake one resource, the same for the export and for the size in the memory map.
QStringList bakerArguments(const Resource &resource, const QString &sourcePath, const QString &bakerFormat,
                           const QString &outC, const QString &outBin);

// Bakes every resource, places them, and writes the `.bin` files and `assets.h` to the output folder. It blocks the
// calling thread while each baker runs. Studio calls it from the GUI thread, and the project must not change meanwhile.
// With `mappedData` false, the data resources of memory that the CPU can address are left out, as the C export needs: it
// makes arrays of those. In a .bin, a data asset is followed by its CRC-32.
ExportReport run(const Project &project, bool mappedData = true);

}  // namespace Exporter
