// "Check against device": draws one screen the way the device does, so that you can see where the canvas differs.
//
// The canvas draws in 32-bit color and reduces the colors afterwards, and a device draws in its own format. The
// two can differ by one step where a pixel blends two colors (see "Canvas and device differences" in EXPORT.md).
// This class exports the open screen as C code for the display format of the project, builds it with the library and
// a small program that stands in for the board (templates/device_check.c), runs it, and reads back the frame.
//
// It works in the background: the export runs on a worker thread, and each compiler step and the run are
// `QProcess` jobs that report through the event loop, so the window never waits. A new `start()` cancels the one
// that runs. The result of an unchanged screen comes from a cache.
//
// Create it and call everything on it from the GUI thread. The compiler is optional: without one, `start()` reports
// `NoCompiler` and says how to set one up (see Toolchain.h).
#pragma once

#include <QHash>
#include <QImage>
#include <QObject>
#include <QProcess>
#include <QThread>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <memory>

#include "core/Document.h"
#include "core/Project.h"
#include "core/Toolchain.h"

// Everything the check needs, copied from the project so that the worker thread never touches the live objects.
struct DeviceCheckRequest {
    Project::State state;               // the settings, screens, resources, and memories of the project
    QString projectDir;                 // where the relative paths in `state` start
    QHash<QString, QString> screens;    // the text of each screen of `state.screens` now, with unsaved edits
    QString screen;                     // the screen to draw, as it is in `state.screens`
    DeviceSettings device;              // the size and format of the display

    // Copies what the check needs. `open` maps the screens that are open to their documents, so that their unsaved
    // edits count. Any other screen is read from its file.
    static DeviceCheckRequest of(const Project &project, const QHash<QString, const Document *> &open, const QString &screen);
};

struct DeviceCheckResult {
    enum class Status {
        Ok,
        NoCompiler,         // no compiler was found. `message` says how to set one.
        ExportFailed,       // the export reported an error, which `message` quotes
        BuildFailed,        // the compiler reported an error, which `message` quotes
        RunFailed,          // the program didn't run, or didn't draw
        Cancelled,          // a newer request replaced this one
    };

    Status status = Status::Cancelled;
    QImage frame;                       // the device's frame, in 32-bit color, when `status` is Ok
    QString message;                    // what went wrong, in plain words, with the compiler's own words for a build
    bool fromCache = false;             // the frame came from an earlier run of the same inputs
    QString compiler;                   // which compiler built it, for a person
    qint64 milliseconds = 0;            // how long the whole check took
    bool ok() const { return status == Status::Ok; }
};

class DeviceCheck : public QObject {
    Q_OBJECT
public:
    explicit DeviceCheck(QObject *parent = nullptr);
    ~DeviceCheck() override;

    // Starts a check, and cancels the one that runs. `finished()` follows, with the result.
    void start(const DeviceCheckRequest &request);
    // Cancels the check that runs, if there is one. `finished()` follows with `Cancelled`.
    void cancel();
    // True from `start()` until `finished()`.
    bool running() const { return m_running; }

    // Where the frames and the built library are kept. The default is under the cache folder of the user. A test sets
    // its own, so that it doesn't see another run's files.
    void setCacheDir(const QString &dir) { m_cacheDir = dir; }
    QString cacheDir() const;
    // Uses this compiler and not the one that `Toolchain::find()` gives. A toolchain with a `problem` and no compiler
    // makes every check report `NoCompiler`. Pass a default `Toolchain()` to search again.
    void setToolchain(const Toolchain &toolchain)
    {
        m_fixed = toolchain;
        m_haveFixed = toolchain.ok() || !toolchain.problem.isEmpty();
        m_found = Toolchain();
    }
    // The mgui source tree, which has `include`, `src`, and `src/widgets`. The default is the one that Studio was built
    // from, or the folder in the `MGUI_ROOT` environment variable.
    void setLibraryRoot(const QString &root) { m_root = root; }
    QString libraryRoot() const;
    // The toolchain that the next check uses. It searches once and remembers, until the setting changes.
    Toolchain toolchain();
    // The key of the last check, which names its files in the cache. For tests.
    QString lastKey() const { return m_key; }

signals:
    // `step` says what is happening, such as "Building the library", and `percent` is a rough guess from 0 to 100.
    void progress(const QString &step, int percent);
    // The check ended. Every `start()` gets exactly one.
    void finished(const DeviceCheckResult &result);

private:
    struct ExportStage {
        bool ok = false;
        QString error;                  // for a person, when `ok` is false
        QString cDir;                   // the exported C folder
        QString buildDir;               // where the .bin files are
        QString stubs;                  // C source for the functions that the application writes
    };
    struct Step {
        QString label;
        int percent = 0;
        QString script;                 // the file that runs, for the MSVC steps
        QString program;                // for the others
        QStringList args;
        QString workDir;
        QString marker;                 // a file to write when the step works, for the library
    };

    QString computeKey(const DeviceCheckRequest &request, const Toolchain &tc) const;
    static ExportStage exportStage(const DeviceCheckRequest &request, const QString &workDir);
    void onExported();
    void planSteps(const ExportStage &stage);
    void nextStep();
    void onStepFinished(int code, QProcess::ExitStatus status);
    void runProgram();
    void finish(DeviceCheckResult result);
    QStringList libraryFiles() const;
    QString templateFile(const QString &name) const;
    QString writeStepScript(const QString &name, const QStringList &commands) const;

    QString m_cacheDir, m_root;
    Toolchain m_fixed, m_found;
    bool m_haveFixed = false;
    QString m_foundFor;                 // the setting that `m_found` was searched with
    bool m_running = false;
    quint64 m_generation = 0;
    DeviceCheckRequest m_request;
    Toolchain m_tc;
    QString m_key, m_work, m_frameFile, m_cDir, m_buildDir;
    qint64 m_started = 0;
    QProcess *m_process = nullptr;
    ExportStage m_stage;
    QList<QThread *> m_threads;         // workers that may still run after a cancel
    QList<Step> m_steps;
    int m_step = 0;
    QByteArray m_output;
    QString m_failedLabel;
    QString m_libDir;
};
