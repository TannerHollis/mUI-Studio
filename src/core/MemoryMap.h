// Where each resource and document would land in each memory, and how full the memory is, without a
// build. It lays things out the way the exporter does, and takes the size of each resource from the
// baker, which it runs in the background and remembers.
#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include "core/Project.h"

// What the map needs from a project. A dialog can fill one in from its unsaved fields.
struct MapInput {
    QList<MemoryRegion> memories;
    QList<Resource> resources;
    QStringList screens;                // names
    QHash<QString, QString> screenDocs; // the document of each screen
    QString documentMemory;
    bool packDocuments = false;
    QString bakerFormat;
    QString baseDir;

    // Copies what the map needs from an open project.
    static MapInput of(const Project &project);
};

// One resource or document in a memory.
struct MapEntry {
    enum Kind { Image, Font, Document, Data } kind = Image;
    QString name;
    quint32 address = 0;
    quint32 size = 0;                   // 0 while it is pending
    bool pending = false;               // the baker hasn't told the size yet
    QString error;                      // why the baker failed, if it did
};

// One memory with what goes in it.
struct MapMemory {
    QString name;
    quint32 base = 0;
    quint32 capacity = 0;
    quint32 used = 0;                   // to the end of the last entry that has a size
    QList<MapEntry> entries;
    bool pending = false;               // some size is still unknown, so `used` is a lower bound
    bool overflow() const { return used > capacity; }
    quint32 free() const { return used < capacity ? capacity - used : 0; }
};

// The shared planner. Use it from the GUI thread only: it starts the baker with `QProcess`, which reports back through
// the event loop, so nothing runs on another thread and nothing needs a lock.
class MemoryMap : public QObject {
    Q_OBJECT
public:
    // The one planner, so that a size that the baker told once is remembered by every dialog.
    static MemoryMap &instance();

    // The layout. A size that isn't known yet starts a bake and is marked pending.
    QList<MapMemory> plan(const MapInput &input);

    // Waits, with the event loop running, until no bake is running. For tests.
    bool waitUntilSettled(int timeoutMs);

signals:
    // A size arrived. Ask for the plan again.
    void sizesChanged();

private:
    MemoryMap() = default;
    struct Size {
        bool known = false;
        quint32 bytes = 0;
        QString error;
    };
    QHash<QString, Size> m_sizes;       // by key
    QSet<QString> m_pending;
    QString key(const MapInput &input, const Resource &r) const;
    void start(const MapInput &input, const Resource &r, const QString &key);
};
