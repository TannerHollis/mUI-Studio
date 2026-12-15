// A project: the hardware description, the screens, and the resources.
//
// It lives in a `.mguiproj` file next to the screens. The display and the
// memories tell the exporter how to bake assets and where to place them.
#pragma once

#include <QList>
#include <QObject>
#include <QUndoStack>
#include <functional>
#include <QString>
#include <QStringList>

#include "core/Document.h"

struct MemoryRegion {
    enum class Kind { Mapped, External };   // Mapped: the CPU reads it as memory. External: a storage hook reads it.
    QString name;                           // a C identifier, such as "flash" or "qspi"
    Kind kind = Kind::External;
    quint32 base = 0;                       // the address to program the .bin at
    quint32 size = 0;                       // bytes
    quint32 align = 4;                      // assets start on multiples of this, such as a flash sector
};

struct Resource {
    enum class Kind { Image, Font };
    QString name;                           // a C identifier, and the name that a document uses
    Kind kind = Kind::Image;
    QString source;                         // a .png or .ttf, relative to the project file
    QString memory;                         // the region that holds it

    // Images
    QString imageType = QStringLiteral("native");   // native, native-alpha, a1..a8, argb, p1..p8
    bool rle = false;
    // Fonts
    int fontSize = 14;
    int bpp = 4;                            // 1, 2, 4 or 8
    QString ranges = QStringLiteral("ascii");
    bool kerning = true;
};

struct DisplayConfig {
    int width = 320;
    int height = 240;
    QString format = QStringLiteral("rgb565");
    bool swapBytes = false;                 // RGB565 with the bytes swapped, as many SPI controllers need

    // The name that the baker uses for the format.
    QString bakerFormat() const { return format == QLatin1String("rgb565") && swapBytes ? QStringLiteral("rgb565swap") : format; }
};

class Project : public QObject {
    Q_OBJECT
public:
    explicit Project(QObject *parent = nullptr);

    bool isOpen() const { return !m_path.isEmpty(); }
    const QString &path() const { return m_path; }
    QString dir() const;
    QString name() const { return m_name; }
    void setName(const QString &name) { m_name = name; touch(); }
    bool isModified() const { return m_modified; }

    // Everything in a project that a person edits, as one value. A project edit is the change from
    // one State to another.
    struct State {
        QString name;
        DisplayConfig display;
        QList<MemoryRegion> memories;
        QList<Resource> resources;
        QStringList screens;
        QString outputDir;
        QString documentMemory;
        bool packDocuments = false;
    };
    State state() const;
    void restore(const State &state);

    // Runs `change` on this project and records it for Undo and Redo as one step called `text`.
    void edit(const QString &text, const std::function<void(Project &)> &change);
    QUndoStack *undo() { return &m_undo; }

    DisplayConfig display;
    QList<MemoryRegion> memories;
    QList<Resource> resources;
    QStringList screens;                    // relative to the project file
    QString outputDir = QStringLiteral("build");

    // Runtime documents. When `documentMemory` names a memory, the build puts each screen in it as a
    // document that `mg_rt_load` (or, if `packDocuments` is set, `mg_rt_load_packed`) can read.
    QString documentMemory;
    bool packDocuments = false;

    // Starts a project in `path` with sensible defaults: a 320 x 240 RGB565
    // display and one external memory.
    void create(const QString &path, const QString &name);
    bool load(const QString &path, QString *error);
    bool save(QString *error);
    void close();
    void touch() { m_modified = true; emit changed(); }

    QString resolve(const QString &relative) const;     // to an absolute path
    QString relativeTo(const QString &absolute) const;
    MemoryRegion *memory(const QString &name);
    const MemoryRegion *memory(const QString &name) const;
    Resource *resource(const QString &name);

    // Problems that would stop an export, in plain words. Empty means fine.
    QStringList validate() const;

    static bool isIdentifier(const QString &s);
    static QString toXml(const Project &p);

signals:
    void changed();                         // anything in the project
    void opened();                          // a project was created, loaded or closed

private:
    QString m_path;
    QString m_name;
    bool m_modified = false;
    QUndoStack m_undo;
};
