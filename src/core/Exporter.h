// Bakes a project's resources and places them in the project's memories.
//
// For each resource it runs `mg_bake`. For each memory it packs that memory's
// resources into one .bin, to be programmed at the memory's base address, then
// writes `assets.h` with the address and size of every resource.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include "core/Project.h"

struct PlacedAsset {
    QString name;
    QString memory;
    quint32 address = 0;
    quint32 size = 0;
};

struct MemoryUse {
    QString name;
    quint32 base = 0;
    quint32 capacity = 0;
    quint32 used = 0;               // up to the end of the last asset
    QString binPath;
    bool overflow() const { return used > capacity; }
};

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

// Finds mg_bake next to the program, or in `MGUI_BAKE` if that is set.
QString bakerPath();

ExportReport run(const Project &project);

}  // namespace Exporter
