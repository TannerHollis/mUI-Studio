#include "core/DeviceCheck.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>

#include "core/StaticExporter.h"
#include "core/XmlIO.h"

#ifndef STUDIO_TEMPLATE_DIR
#error "STUDIO_TEMPLATE_DIR is the folder with templates/device_check.c."
#endif
#ifndef STUDIO_LIBRARY_ROOT
#define STUDIO_LIBRARY_ROOT ""
#endif

namespace {

constexpr int kKeyVersion = 1;          // change it when the way the check works changes, so old cache entries stop counting

QString slashes(const QString &path) { return QDir::fromNativeSeparators(path); }

QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

bool writeFile(const QString &path, const QString &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

QString stamp(const QString &path)
{
    const QFileInfo fi(path);
    return QStringLiteral("%1:%2:%3").arg(path).arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch());
}

// The functions that the application writes, as empty ones, so that the program links. The check draws the first
// frame, so no handler ever needs to do anything.
QString stubsFor(const QString &hooksHeader)
{
    QString out = QStringLiteral("/* Made by Studio for the device check. */\n#include \"mgui/mgui.h\"\n#include \"ui_hooks.h\"\n\n");
    static const QRegularExpression proto(QStringLiteral("^(void|int32_t)\\s+(ui_\\w+)\\(([^)]*)\\);"), QRegularExpression::MultilineOption);
    auto it = proto.globalMatch(hooksHeader);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += QStringLiteral("%1 %2(%3) { %4}\n").arg(m.captured(1), m.captured(2), m.captured(3),
                                                       m.captured(1) == QLatin1String("void") ? QString() : QStringLiteral("return 0; "));
    }
    return out;
}

}  // namespace

// ------------------------------------------------------------------------------------------------ the request

DeviceCheckRequest DeviceCheckRequest::of(const Project &project, const QHash<QString, const Document *> &open, const QString &screen)
{
    DeviceCheckRequest r;
    r.state = project.state();
    r.projectDir = project.dir();
    r.screen = screen;
    r.device = { project.display.width, project.display.height, project.display.format };
    for (const QString &rel : r.state.screens) {
        if (const Document *doc = open.value(rel, nullptr)) r.screens.insert(rel, XmlIO::write(doc->root(), doc->device()));
        else r.screens.insert(rel, readFile(project.resolve(rel)));
    }
    return r;
}

// ------------------------------------------------------------------------------------------------ the object

DeviceCheck::DeviceCheck(QObject *parent) : QObject(parent) {}

DeviceCheck::~DeviceCheck()
{
    ++m_generation;
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(3000);
    }
    for (QThread *t : std::as_const(m_threads)) t->wait();
}

QString DeviceCheck::cacheDir() const
{
    if (!m_cacheDir.isEmpty()) return m_cacheDir;
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/device-check");
}

QString DeviceCheck::libraryRoot() const
{
    if (!m_root.isEmpty()) return m_root;
    const QString env = qEnvironmentVariable("MGUI_ROOT");
    return env.isEmpty() ? QString::fromUtf8(STUDIO_LIBRARY_ROOT) : env;
}

Toolchain DeviceCheck::toolchain()
{
    if (m_haveFixed) return m_fixed;
    const QString setting = Toolchain::configuredPath();
    // Search again if the setting changed, or if the last search found nothing, because the user may have installed one.
    if (m_foundFor != setting || !m_found.ok()) {
        m_found = Toolchain::find();
        m_foundFor = setting;
    }
    return m_found;
}

QString DeviceCheck::templateFile(const QString &name) const
{
    for (const QString &dir : { QStringLiteral(STUDIO_TEMPLATE_DIR), QCoreApplication::applicationDirPath() + QStringLiteral("/templates") }) {
        const QString path = dir + QLatin1Char('/') + name;
        if (QFileInfo::exists(path)) return path;
    }
    return {};
}

QStringList DeviceCheck::libraryFiles() const
{
    QStringList files;
    for (const char *sub : { "src", "src/widgets" }) {
        const QDir d(libraryRoot() + QLatin1Char('/') + QLatin1String(sub));
        for (const QString &f : d.entryList({ QStringLiteral("*.c") }, QDir::Files, QDir::Name)) files << slashes(d.filePath(f));
    }
    return files;
}

QString DeviceCheck::computeKey(const DeviceCheckRequest &r, const Toolchain &tc) const
{
    QCryptographicHash h(QCryptographicHash::Sha1);
    auto add = [&h](const QString &s) { h.addData(s.toUtf8()); h.addData(QByteArrayView("\n")); };
    add(QString::number(kKeyVersion));
    add(tc.id());
    add(stamp(QCoreApplication::applicationFilePath()));        // another build of Studio may export differently
    add(stamp(templateFile(QStringLiteral("device_check.c"))));
    add(stamp(templateFile(QStringLiteral("mgs.c"))));
    for (const QString &f : libraryFiles()) add(stamp(f));
    for (const QString &f : QDir(libraryRoot() + QStringLiteral("/include/mgui")).entryList({ QStringLiteral("*.h") }, QDir::Files))
        add(stamp(libraryRoot() + QStringLiteral("/include/mgui/") + f));
    add(r.screen);
    add(QStringLiteral("%1x%2 %3").arg(r.device.width).arg(r.device.height).arg(r.device.format));
    const Project::State &s = r.state;
    add(QStringLiteral("%1 %2 %3 %4").arg(s.display.width).arg(s.display.height).arg(s.display.format).arg(s.display.swapBytes));
    for (const MemoryRegion &m : s.memories)
        add(QStringLiteral("mem %1 %2 %3 %4 %5").arg(m.name).arg(int(m.kind)).arg(m.base).arg(m.size).arg(m.align));
    for (const Resource &res : s.resources) {
        add(QStringLiteral("res %1 %2 %3 %4 %5 %6 %7 %8 %9 %10").arg(res.name).arg(int(res.kind)).arg(res.source, res.memory, res.imageType)
               .arg(res.rle).arg(res.fontSize).arg(res.bpp).arg(res.ranges).arg(res.kerning));
        add(stamp(QDir(r.projectDir).absoluteFilePath(res.source)));
    }
    for (const QString &rel : s.screens) {
        add(rel);
        add(r.screens.value(rel));
    }
    return QString::fromLatin1(h.result().toHex());
}

// ------------------------------------------------------------------------------------------------ start

void DeviceCheck::start(const DeviceCheckRequest &request)
{
    if (m_running) cancel();
    m_running = true;
    ++m_generation;
    m_request = request;
    m_started = QDateTime::currentMSecsSinceEpoch();
    m_output.clear();

    m_tc = toolchain();
    if (!m_tc.ok()) {
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::NoCompiler;
        r.message = m_tc.problem;
        QTimer::singleShot(0, this, [this, r] { finish(r); });
        return;
    }
    if (libraryFiles().isEmpty() || templateFile(QStringLiteral("device_check.c")).isEmpty()) {
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::RunFailed;
        r.message = tr("Studio can't find the mgui library sources (looked in %1), or its own templates. Set the MGUI_ROOT "
                       "environment variable to the folder that has the `src` and `include` folders.").arg(QDir::toNativeSeparators(libraryRoot()));
        QTimer::singleShot(0, this, [this, r] { finish(r); });
        return;
    }

    m_key = computeKey(request, m_tc);
    m_frameFile = cacheDir() + QStringLiteral("/frames/") + m_key + QStringLiteral(".raw");
    const qint64 want = qint64(request.device.width) * request.device.height * 4;
    QFile cached(m_frameFile);
    if (cached.size() == want && cached.open(QIODevice::ReadOnly)) {
        const QByteArray raw = cached.readAll();
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::Ok;
        r.frame = QImage(reinterpret_cast<const uchar *>(raw.constData()), request.device.width, request.device.height, QImage::Format_ARGB32).copy();
        r.fromCache = true;
        r.compiler = m_tc.description;
        QTimer::singleShot(0, this, [this, r] { finish(r); });
        return;
    }

    m_work = cacheDir() + QStringLiteral("/work/") + m_key;
    QDir(m_work).removeRecursively();
    QDir().mkpath(m_work);
    emit progress(tr("Exporting the screen"), 5);
    const quint64 gen = m_generation;
    auto stage = std::make_shared<ExportStage>();
    const QString work = m_work;
    QThread *t = QThread::create([request, work, stage] { *stage = exportStage(request, work); });
    m_threads << t;
    connect(t, &QThread::finished, this, [this, t, stage, gen] {
        m_threads.removeAll(t);
        t->deleteLater();
        if (gen != m_generation || !m_running) return;
        m_stage = *stage;
        onExported();
    });
    t->start();
}

void DeviceCheck::cancel()
{
    if (!m_running) return;
    ++m_generation;
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(3000);
        m_process->deleteLater();
        m_process = nullptr;
    }
    DeviceCheckResult r;
    r.status = DeviceCheckResult::Status::Cancelled;
    r.message = tr("The check was cancelled.");
    finish(r);
}

void DeviceCheck::finish(DeviceCheckResult result)
{
    m_running = false;
    result.milliseconds = QDateTime::currentMSecsSinceEpoch() - m_started;
    if (result.compiler.isEmpty()) result.compiler = m_tc.description;
    emit finished(result);
}

// ------------------------------------------------------------------------------------------------ the export

DeviceCheck::ExportStage DeviceCheck::exportStage(const DeviceCheckRequest &r, const QString &workDir)
{
    ExportStage out;
    // A project of its own in the work folder, so that the check never writes next to the real project.
    Project tmp;
    tmp.create(workDir + QStringLiteral("/check.mguiproj"), QStringLiteral("check"));
    tmp.display = r.state.display;
    tmp.memories = r.state.memories;
    tmp.resources = r.state.resources;
    for (Resource &res : tmp.resources) res.source = QDir(r.projectDir).absoluteFilePath(res.source);
    tmp.outputDir = QStringLiteral("build");
    tmp.screens.clear();
    QString shown;
    for (const QString &rel : r.state.screens) {
        const QString name = QFileInfo(rel).fileName();
        if (!writeFile(workDir + QLatin1Char('/') + name, r.screens.value(rel))) {
            out.error = QObject::tr("Studio can't write to its cache folder, %1.").arg(QDir::toNativeSeparators(workDir));
            return out;
        }
        tmp.screens << name;
        if (rel == r.screen) shown = name;
    }
    if (shown.isEmpty()) {
        out.error = QObject::tr("The screen “%1” isn't in the project.").arg(r.screen);
        return out;
    }
    StaticExportOptions options;
    const StaticExportReport report = StaticExporter::run(tmp, options);
    if (!report.ok) {
        out.error = report.errors.join(QLatin1Char('\n'));
        if (out.error.isEmpty()) out.error = QObject::tr("The export failed.");
        return out;
    }
    out.cDir = report.outputDir;
    out.buildDir = QDir(workDir).filePath(QStringLiteral("build"));
    out.stubs = stubsFor(readFile(out.cDir + QStringLiteral("/ui_hooks.h")));
    out.ok = true;
    return out;
}

void DeviceCheck::onExported()
{
    if (!m_stage.ok) {
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::ExportFailed;
        r.message = tr("The export stopped, so there is nothing to build:\n%1").arg(m_stage.error);
        finish(r);
        return;
    }
    m_cDir = slashes(m_stage.cDir);
    m_buildDir = slashes(m_stage.buildDir);
    planSteps(m_stage);
    m_step = 0;
    nextStep();
}

// ------------------------------------------------------------------------------------------------ the steps

// Writes the file that runs the compiler for one step. With Visual Studio, `cl` needs the environment that vcvars64.bat
// sets up, and a script is the way to run both in one process.
QString DeviceCheck::writeStepScript(const QString &name, const QStringList &commands) const
{
    QString text = QStringLiteral("@echo off\r\n");
    if (!m_tc.vcvars.isEmpty()) text += QStringLiteral("call \"%1\" >nul 2>&1\r\nif errorlevel 1 (echo Visual Studio's environment script failed: %1& exit /b 1)\r\n").arg(m_tc.vcvars);
    for (const QString &c : commands) text += c + QStringLiteral("\r\nif errorlevel 1 exit /b 1\r\n");
    const QString path = m_work + QLatin1Char('/') + name;
    writeFile(path, text);
    return QDir::toNativeSeparators(path);
}

void DeviceCheck::planSteps(const ExportStage &stage)
{
    m_steps.clear();
    const QString root = slashes(libraryRoot());
    const QString config = readFile(stage.cDir + QStringLiteral("/config.h"));
    QCryptographicHash lh(QCryptographicHash::Sha1);
    lh.addData(config.toUtf8());
    lh.addData(m_tc.id().toUtf8());
    for (const QString &f : libraryFiles()) lh.addData(stamp(f).toUtf8());
    for (const QString &f : QDir(root + QStringLiteral("/include/mgui")).entryList({ QStringLiteral("*.h") }, QDir::Files))
        lh.addData(stamp(root + QStringLiteral("/include/mgui/") + f).toUtf8());
    m_libDir = slashes(cacheDir()) + QStringLiteral("/lib/") + QString::fromLatin1(lh.result().toHex());
    const QString marker = m_libDir + QStringLiteral("/built.ok");
    const QString exe = m_work + QStringLiteral("/device_check") + (m_tc.kind == Toolchain::Kind::Msvc ? QStringLiteral(".exe") : QString());
    const QString harness = slashes(templateFile(QStringLiteral("device_check.c")));
    const QString stubs = m_work + QStringLiteral("/stubs.c");
    writeFile(stubs, stage.stubs);
    const QStringList own = { harness, slashes(stubs) };
    QStringList generated;
    for (const char *f : { "ui.c", "ui_assets.c", "ui_script.c", "mgs.c" }) generated << m_cDir + QLatin1Char('/') + QLatin1String(f);
    QStringList coreFiles, widgetFiles;
    for (const QString &f : libraryFiles()) (f.contains(QStringLiteral("/src/widgets/")) ? widgetFiles : coreFiles) << f;

    const bool msvc = m_tc.kind == Toolchain::Kind::Msvc;
    auto quoted = [](const QString &s) { return QLatin1Char('"') + s + QLatin1Char('"'); };
    const QString common = msvc ? QStringLiteral("/nologo /O1 /W0 /D_CRT_SECURE_NO_WARNINGS /DMG_CONFIG_FILE=\\\"config.h\\\" /I%1 /I%2")
                                      .arg(quoted(root + QStringLiteral("/include")), quoted(m_cDir))
                                : QString();

    if (!QFileInfo::exists(marker)) {
        if (msvc) {
            QStringList cmds;
            for (const auto &part : { std::make_pair(QStringLiteral("core"), coreFiles), std::make_pair(QStringLiteral("widgets"), widgetFiles) }) {
                const QString dir = m_libDir + QLatin1Char('/') + part.first;
                QDir().mkpath(dir);
                QString rsp = common + QStringLiteral(" /c /MP /Fo%1\n").arg(quoted(dir + QLatin1Char('/')));
                for (const QString &f : part.second) rsp += quoted(f) + QLatin1Char('\n');
                const QString rspPath = m_work + QStringLiteral("/lib_") + part.first + QStringLiteral(".rsp");
                writeFile(rspPath, rsp);
                cmds << QStringLiteral("\"%1\" @\"%2\"").arg(QDir::toNativeSeparators(m_tc.compiler), QDir::toNativeSeparators(rspPath));
            }
            cmds << QStringLiteral("echo ok> \"%1\"").arg(QDir::toNativeSeparators(marker));
            Step s;
            s.label = tr("Building the library");
            s.percent = 25;
            s.script = writeStepScript(QStringLiteral("lib.bat"), cmds);
            m_steps << s;
        } else {
            for (const auto &part : { std::make_pair(QStringLiteral("core"), coreFiles), std::make_pair(QStringLiteral("widgets"), widgetFiles) }) {
                const QString dir = m_libDir + QLatin1Char('/') + part.first;
                QDir().mkpath(dir);
                Step s;
                s.label = tr("Building the library");
                s.percent = part.first == QLatin1String("core") ? 20 : 40;
                s.program = m_tc.compiler;
                s.args = { QStringLiteral("-c"), QStringLiteral("-O1"), QStringLiteral("-w"), QStringLiteral("-DMG_CONFIG_FILE=\"config.h\""),
                           QStringLiteral("-I") + root + QStringLiteral("/include"), QStringLiteral("-I") + m_cDir };
                s.args += part.second;
                s.workDir = dir;
                if (part.first == QLatin1String("widgets")) s.marker = marker;
                m_steps << s;
            }
        }
    }

    // Linking the program: the files that Studio exported, the harness, and the library.
    QStringList objs;
    for (const QString &sub : { QStringLiteral("core"), QStringLiteral("widgets") }) {
        const QDir d(m_libDir + QLatin1Char('/') + sub);
        for (const QString &f : d.entryList({ msvc ? QStringLiteral("*.obj") : QStringLiteral("*.o") }, QDir::Files)) objs << slashes(d.filePath(f));
    }
    // The objects of a library that hasn't been built yet don't exist, so list them from the sources.
    if (!QFileInfo::exists(marker)) {
        objs.clear();
        for (const QString &f : coreFiles) objs << m_libDir + QStringLiteral("/core/") + QFileInfo(f).completeBaseName() + (msvc ? QStringLiteral(".obj") : QStringLiteral(".o"));
        for (const QString &f : widgetFiles) objs << m_libDir + QStringLiteral("/widgets/") + QFileInfo(f).completeBaseName() + (msvc ? QStringLiteral(".obj") : QStringLiteral(".o"));
    }
    Step link;
    link.label = tr("Building the program");
    link.percent = 70;
    if (msvc) {
        QDir().mkpath(m_work + QStringLiteral("/obj"));
        QString rsp = common + QStringLiteral(" /Fo%1 /Fe%2\n").arg(quoted(m_work + QStringLiteral("/obj/")), quoted(exe));
        for (const QString &f : own + generated + objs) rsp += quoted(f) + QLatin1Char('\n');
        const QString rspPath = m_work + QStringLiteral("/link.rsp");
        writeFile(rspPath, rsp);
        link.script = writeStepScript(QStringLiteral("link.bat"), { QStringLiteral("\"%1\" @\"%2\"").arg(QDir::toNativeSeparators(m_tc.compiler), QDir::toNativeSeparators(rspPath)) });
    } else {
        link.program = m_tc.compiler;
        link.args = { QStringLiteral("-O1"), QStringLiteral("-w"), QStringLiteral("-DMG_CONFIG_FILE=\"config.h\""), QStringLiteral("-I") + root + QStringLiteral("/include"),
                      QStringLiteral("-I") + m_cDir, QStringLiteral("-o"), exe };
        link.args += own + generated + objs;
        link.args << QStringLiteral("-lm");
        link.workDir = m_work;
    }
    m_steps << link;

    // Running it. The memories of the project are files: the ones that the CPU reads at fixed addresses, and the ones that
    // a storage hook reads.
    Step run;
    run.label = tr("Drawing the screen");
    run.percent = 90;
    run.program = exe;
    run.args = { m_work + QStringLiteral("/frame.raw"), QFileInfo(m_request.screen).completeBaseName() };
    for (const MemoryRegion &m : m_request.state.memories) {
        const QString bin = m_buildDir + QLatin1Char('/') + m.name + QStringLiteral(".bin");
        if (m.kind == MemoryRegion::Kind::Mapped) run.args << QStringLiteral("m:%1:%2:%3").arg(m.base, 0, 16).arg(m.size).arg(bin);
        else run.args << QStringLiteral("e:%1:%2").arg(m.base, 0, 16).arg(bin);
    }
    run.workDir = m_work;
    m_steps << run;
}

void DeviceCheck::nextStep()
{
    if (m_step >= m_steps.size()) return;
    const Step &s = m_steps[m_step];
    emit progress(s.label, s.percent);
    m_output.clear();
    m_failedLabel = s.label;
    if (m_process) m_process->deleteLater();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    if (!s.workDir.isEmpty()) m_process->setWorkingDirectory(s.workDir);
    const quint64 gen = m_generation;
    connect(m_process, &QProcess::readyRead, this, [this] { m_output += m_process->readAll(); });
    connect(m_process, &QProcess::finished, this, [this, gen](int code, QProcess::ExitStatus st) {
        if (gen == m_generation) onStepFinished(code, st);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, gen](QProcess::ProcessError e) {
        if (gen != m_generation || e != QProcess::FailedToStart) return;
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::BuildFailed;
        r.message = tr("%1 didn't start: %2").arg(m_failedLabel, m_process->errorString());
        finish(r);
    });
    if (!s.script.isEmpty()) {
#ifdef Q_OS_WIN
        m_process->setProgram(QStringLiteral("cmd.exe"));
        m_process->setNativeArguments(QStringLiteral("/d /s /c \"\"%1\"\"").arg(s.script));
#else
        m_process->setProgram(s.script);
#endif
        m_process->start();
    } else {
        m_process->start(s.program, s.args);
    }
}

void DeviceCheck::onStepFinished(int code, QProcess::ExitStatus status)
{
    const Step &s = m_steps[m_step];
    const bool isRun = m_step == m_steps.size() - 1;
    if (status != QProcess::NormalExit || code != 0) {
        DeviceCheckResult r;
        QString text = QString::fromLocal8Bit(m_output).trimmed();
        const QStringList lines = text.split(QRegularExpression(QStringLiteral("\r?\n")));
        if (lines.size() > 30) text = lines.mid(0, 30).join(QLatin1Char('\n')) + tr("\n…and %n more line(s)", nullptr, int(lines.size()) - 30);
        r.status = isRun ? DeviceCheckResult::Status::RunFailed : DeviceCheckResult::Status::BuildFailed;
        r.message = isRun ? tr("The program that draws the screen stopped (exit code %1):\n%2").arg(code).arg(text)
                          : tr("“%1” failed with the compiler's message:\n%2").arg(s.label, text);
        finish(r);
        return;
    }
    if (!s.marker.isEmpty()) writeFile(s.marker, QStringLiteral("ok\n"));
    if (isRun) {
        runProgram();
        return;
    }
    ++m_step;
    nextStep();
}

void DeviceCheck::runProgram()
{
    const QString frame = m_work + QStringLiteral("/frame.raw");
    QFile f(frame);
    const qint64 want = qint64(m_request.device.width) * m_request.device.height * 4;
    if (!f.open(QIODevice::ReadOnly) || f.size() != want) {
        DeviceCheckResult r;
        r.status = DeviceCheckResult::Status::RunFailed;
        r.message = tr("The program ran, but it didn't write a frame of %1 by %2 pixels.").arg(m_request.device.width).arg(m_request.device.height);
        finish(r);
        return;
    }
    const QByteArray raw = f.readAll();
    f.close();
    QDir().mkpath(QFileInfo(m_frameFile).absolutePath());
    QFile::remove(m_frameFile);
    QFile::copy(frame, m_frameFile);
    QDir(m_work).removeRecursively();
    DeviceCheckResult r;
    r.status = DeviceCheckResult::Status::Ok;
    r.frame = QImage(reinterpret_cast<const uchar *>(raw.constData()), m_request.device.width, m_request.device.height, QImage::Format_ARGB32).copy();
    emit progress(tr("Done"), 100);
    finish(r);
}
