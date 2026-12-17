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

// A screen as a runtime document in a memory.
struct PlacedDocument {
    QString name;               // the screen's name, such as "settings"
    QString memory;
    quint32 address = 0;
    quint32 originalSize = 0;
    quint32 storedSize = 0;     // what the memory holds: the packed size, or the original if it is not packed
    bool packed = false;        // it starts with the packed header
};

// The flash that `mui_rt_load_packed()` and its decoder cost on a Cortex-M0+, as the runtime's size test
// `size_ts_packed_m0` measures it. See docs/COMPRESSED_DOCUMENTS.md. If the runtime's figures change, change these two
// numbers and nothing else: the warning, the dialog, and the tests read them.
constexpr int kPackedLoaderBytes = 1016;
// The size of documents above which packing saves more than the loader costs.
constexpr int kPackedBreakEvenBytes = 2900;

// What `Exporter::run()` did: whether it worked, what went wrong, and where everything is.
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

// Finds mui_bake next to the program, or in `MUI_BAKE` if that is set. Returns an empty string if there is none.
QString bakerPath();

// The arguments that bake one resource, the same for the export and for the size in the memory map.
QStringList bakerArguments(const Resource &resource, const QString &sourcePath, const QString &bakerFormat,
                           const QString &outC, const QString &outBin);

// Bakes every resource, places them, and writes the `.bin` files and `assets.h` to the output folder. It blocks the
// calling thread while each baker runs. Studio calls it from the GUI thread, and the project must not change meanwhile.
// With `mappedData` false, the data resources of memory that the CPU can address are left out, as the C export needs: it
// makes arrays of those. In a .bin, a data asset is followed by its CRC-32.
ExportReport run(const Project &project, bool mappedData = true);

}  // namespace Exporter
