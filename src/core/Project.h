// SPDX-License-Identifier: GPL-3.0-only
// A project: the hardware description, the screens, and the resources.
//
// It lives in one `.muiproj` file, with the screens. The display and the
// memories tell the exporter how to bake assets and where to place them.
#pragma once

#include <QList>
#include <QMap>
#include <QObject>
#include <QUndoStack>
#include <functional>
#include <QString>
#include <QStringList>

#include "core/Document.h"
#include "core/TargetProfile.h"

// A memory of the device that holds assets, such as an internal flash or an external chip.
struct MemoryRegion {
    enum class Kind { Mapped, External };   // Mapped: the CPU reads it as memory. External: a storage hook reads it.
    QString name;                           // a C identifier, such as "flash" or "qspi"
    Kind kind = Kind::External;
    quint32 base = 0;                       // the address to program the .bin at
    quint32 size = 0;                       // bytes
    quint32 align = 4;                      // assets start on multiples of this, such as a flash sector
};

// A file that the project puts into a memory: a font or an image, which it bakes, or a data file, which scripts read
// as it is.
struct Resource {
    enum class Kind { Image, Font, Data };
    QString name;                           // a C identifier, and the name that a document uses
    Kind kind = Kind::Image;
    QString source;                         // a .png, a .ttf or any other file, relative to the project file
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

// A guide that you put on a screen: a line across it that elements snap to. It is Studio's own, and is not in the export.
struct ScreenGuide {
    bool vertical = true;                   // a vertical guide has an x, and a horizontal one has a y
    int pos = 0;                            // in design pixels, from the top left of the screen
    bool operator==(const ScreenGuide &o) const { return vertical == o.vertical && pos == o.pos; }
};

// The display that the screens run on.
struct DisplayConfig {
    int width = 320;
    int height = 240;
    QString format = QStringLiteral("rgb565");
    bool swapBytes = false;                 // RGB565 with the bytes swapped, as many SPI controllers need

    // The library's style preset of the screens: "dark", "light", "mono", "mui-light" or "mui-dark".
    QString style = QStringLiteral("dark");
    static const QStringList &styles();
    // The function that sets the preset, such as mui_style_mui_light. An unknown name gives the dark one.
    QString styleFunction() const;

    // The name that the baker uses for the format.
    QString bakerFormat() const { return format == QLatin1String("rgb565") && swapBytes ? QStringLiteral("rgb565swap") : format; }
};

// How the binary bundle of a project is laid out. See core/BundleBuilder.h.
struct BundleSettings {
    bool split = false;                     // one file for each section, in place of one ui.bin
    QString memory;                         // where ui.bin, or the table of a split bundle, goes. Empty: not said.
    QString sectionMemory[5];               // for a split bundle: screens, scripts, fonts, images, data. Empty: `memory`.
};

// The open project: its settings, screens, and resources. Create it and use it from the GUI thread only. The
// background bakers read a copy of it (see MemoryMap.h) and never the project itself.
class Project : public QObject {
    Q_OBJECT
public:
    // Makes a project that isn't open.
    explicit Project(QObject *parent = nullptr);

    // True once `create()` or `load()` has given the project a file.
    bool isOpen() const { return !m_path.isEmpty(); }
    // Gives the project another file. `save()` writes there, and relative paths start in its folder.
    void moveTo(const QString &path) { m_path = path; }
    // The `.muiproj` file, or an empty string if no project is open.
    const QString &path() const { return m_path; }
    // The folder of the project file. Relative paths in the project start here.
    QString dir() const;
    // The name shown in the Project Explorer.
    QString name() const { return m_name; }
    // Renames the project and marks it as changed.
    void setName(const QString &name) { m_name = name; touch(); }
    // True if there are changes that `save()` hasn't written.
    bool isModified() const;

    // Everything in a project that a person edits, as one value. A project edit is the change from
    // one State to another.
    struct State {
        QString name;
        DisplayConfig display;
        QList<MemoryRegion> memories;
        QList<Resource> resources;
        QStringList screens, templates;
        QHash<QString, QString> screenText;
        QString outputDir;
        QMap<QString, QList<ScreenGuide>> guides;
        QString globalScript, boardFile;
        BundleSettings bundle;
        bool noFloat = false;
        TargetProfile target;
    };
    // Returns the current settings as one value.
    State state() const;
    // Puts the settings back, as Undo and Redo do. Emits `changed()`.
    void restore(const State &state);

    // Runs `change` on this project and records it for Undo and Redo as one step called `text`.
    void edit(const QString &text, const std::function<void(Project &)> &change);
    // The undo history of the project settings. A screen has its own.
    QUndoStack *undo() { return &m_undo; }

    DisplayConfig display;
    QList<MemoryRegion> memories;
    QList<Resource> resources;
    // The names of the screens, in order, and the `mui` element of each one. The project file holds them both.
    QStringList screens;
    QHash<QString, QString> screenText;
    // The templates, in order. Each is listed by its key, "#Name", and `screenText` holds its `mui` element under that
    // key, so that a template is edited like a screen. No screen name starts with "#".
    QStringList templates;
    static bool isTemplate(const QString &key) { return key.startsWith(QLatin1Char('#')); }
    static QString templateKey(const QString &name) { return QLatin1Char('#') + name; }
    static QString templateName(const QString &key) { return key.mid(1); }
    bool has(const QString &key) const { return screens.contains(key) || templates.contains(key); }
    // Why `name` can't be the name of a new template, or an empty string.
    QString templateNameProblem(const QString &name) const;
    // The `mui` element of a new template: one panel, which is the root of what a script adds.
    static QString blankTemplate();
    QMap<QString, QList<ScreenGuide>> guides;   // the guides of each screen, by name
    QString outputDir = QStringLiteral("build");

    // The global script and the board declarations in the typed script language, relative to the project
    // file. Empty if the project has none.
    QString globalScript, boardFile;
    // The firmware is built without `float` (`MUI_SC_FLOAT=0`), so a script that uses it is a build error.
    bool noFloat = false;
    // What the board supports. Everything is on unless it says otherwise. See core/TargetProfile.h.
    TargetProfile target;

    BundleSettings bundle;

    // The document of a screen, as a device reads it: the settings of the display, then the `mui` element.
    QString screenXml(const QString &name) const;
    // The `mui` element of a screen with nothing on it.
    static QString blankScreen();
    // A name that no screen has, without regard to case: `base`, or `base` and a number.
    QString freeScreenName(const QString &base) const;
    // Gives a screen another name, as one undo step, and points `goto` in every screen at the new name.
    void renameScreen(const QString &from, const QString &to);
    // Makes the `goto` attributes under `root` that name `from` name `to`. Returns true if it changed one.
    static bool retarget(Node *root, const QString &from, const QString &to);
    // A program that edits screens sets this. It writes what it has open into `screenText`, before the project reads it.
    std::function<void()> flush;
    void collect() { if (flush) flush(); }
    // Reads the screens of a project of an older version, which listed a file for each, into the project. The files stay.
    bool inlineScreenFiles(QString *error);

    // Starts a project in `path` with sensible defaults: a 320 x 240 RGB565
    // display and one external memory.
    void create(const QString &path, const QString &name);
    // Reads a project file. Returns false, and says why in `error`, if the file is missing or isn't a project.
    bool load(const QString &path, QString *error);
    // Writes the project file. Returns false, and says why in `error`, if it can't write it.
    bool save(QString *error);
    // Forgets the project, and emits `opened()`.
    void close();
    // True if the project or a screen differs from what was saved or loaded last.
    // Marks the project as changed and emits `changed()`.
    void touch() { m_modified = true; emit changed(); }

    // What a file becomes: by its extension, a font, an image, or else data.
    static Resource::Kind kindOf(const QString &file);
    // The names of the data resources, which a script gives to `asset()`.
    QList<QByteArray> dataNames() const;

    // The files of the project's `assets` folder, which is next to the project file, as paths that are relative to it.
    // Files that your system makes, such as Thumbs.db, aren't in the list.
    QStringList assetFiles() const;
    // The files of `assets` that no resource uses. A build doesn't hold them.
    QStringList unconfiguredAssets() const;
    // A warning that names them, or an empty string.
    QString assetsWarning() const;
    // Copies a file into `assets`, and returns its path there. A file that is in `assets` already stays where it is, and
    // a different file with the same name gets a number, so nothing is written over. Returns an empty string, and says
    // why in `error`, if it can't copy.
    QString importAsset(const QString &file, QString *error);

    // Turns a path that is relative to the project file into an absolute path.
    QString resolve(const QString &relative) const;
    // Turns an absolute path into one that is relative to the project file.
    QString relativeTo(const QString &absolute) const;
    // Finds a memory by name. Returns nullptr if there is none.
    MemoryRegion *memory(const QString &name);
    const MemoryRegion *memory(const QString &name) const;
    // Finds a resource by name. Returns nullptr if there is none.
    Resource *resource(const QString &name);

    // Problems that would stop an export, in plain words. Empty means fine.
    QStringList validate() const;

    // True if `s` is a valid C identifier, which names of memories and resources must be.
    static bool isIdentifier(const QString &s);
    // The text of the project file for `p`.
    static QString toXml(const Project &p);

signals:
    void changed();                         // anything in the project
    void opened();                          // a project was created, loaded or closed
    void screenRenamed(const QString &from, const QString &to);

private:
    QString m_path;
    QString m_name;
    void applyRename(const QString &from, const QString &to);
    friend class RenameScreenCommand;
    QHash<QString, QString> m_savedText;
    bool m_modified = false;
    QUndoStack m_undo;
};
