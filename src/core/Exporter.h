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

// A screen as a runtime document in a memory.
struct PlacedDocument {
    QString name;               // the screen's name, such as "settings"
    QString memory;
    quint32 address = 0;
    quint32 originalSize = 0;
    quint32 storedSize = 0;     // what the memory holds: the packed size, or the original if it is not packed
    bool packed = false;        // it starts with the packed header
};

// The flash that `mg_rt_load_packed()` and its decoder cost on a Cortex-M0+, from docs/COMPRESSED_DOCUMENTS.md.
constexpr int kPackedLoaderBytes = 922;

struct ExportReport {
    bool ok = false;
    QStringList log;                // what happened, in order
    QStringList errors;
    QStringList warnings;
    QList<PlacedAsset> assets;
    QList<MemoryUse> memories;
    QList<PlacedDocument> documents;
    QString headerPath;
    QString outputDir;
};

namespace Exporter {

// Finds mg_bake next to the program, or in `MGUI_BAKE` if that is set.
QString bakerPath();

// The arguments that bake one resource, the same for the export and for the size in the memory map.
QStringList bakerArguments(const Resource &resource, const QString &sourcePath, const QString &bakerFormat,
                           const QString &outC, const QString &outBin);

ExportReport run(const Project &project);

}  // namespace Exporter
