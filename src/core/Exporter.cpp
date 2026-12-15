#include "core/Exporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>

namespace {

struct Run {
    bool ok = false;
    QString out;
};

Run runBaker(const QString &exe, const QStringList &args)
{
    QProcess p;
    p.start(exe, args);
    Run r;
    if (!p.waitForStarted(5000)) { r.out = QObject::tr("Could not start %1.").arg(exe); return r; }
    p.waitForFinished(60000);
    r.out = QString::fromLocal8Bit(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
    r.ok = p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    return r;
}

QString hex32(quint32 v) { return QStringLiteral("0x%1u").arg(v, 8, 16, QLatin1Char('0')).toUpper().replace("0X", "0x").replace("U", "u"); }

}  // namespace

namespace Exporter {

QString bakerPath()
{
    const QByteArray env = qgetenv("MGUI_BAKE");
    if (!env.isEmpty()) return QString::fromLocal8Bit(env);
    QString p = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("mg_bake"));
#ifdef Q_OS_WIN
    p += QStringLiteral(".exe");
#endif
    return p;
}

ExportReport run(const Project &project)
{
    ExportReport rep;
    rep.errors = project.validate();
    if (!project.isOpen()) rep.errors.prepend(QObject::tr("There is no project open."));
    const QString baker = bakerPath();
    if (!QFileInfo::exists(baker)) rep.errors << QObject::tr("The baker isn't there: %1").arg(baker);
    if (!rep.errors.isEmpty()) return rep;

    const QString outDir = project.resolve(project.outputDir);
    const QString objDir = QDir(outDir).filePath(QStringLiteral("obj"));
    QDir().mkpath(objDir);
    rep.outputDir = outDir;

    // 1. Bake every resource.
    QHash<QString, QString> baked;          // resource name -> baked file
    for (const Resource &r : project.resources) {
        const QString bin = QDir(objDir).filePath(r.name + QStringLiteral(".bin"));
        const QString c = QDir(objDir).filePath(r.name + QStringLiteral(".c"));
        QStringList args;
        if (r.kind == Resource::Kind::Font) {
            args << "font" << project.resolve(r.source) << QString::number(r.fontSize) << QString::number(r.bpp)
                 << r.name << c << bin << "--ranges" << r.ranges;
            if (r.kerning) args << "--kern";
        } else {
            args << "image" << project.resolve(r.source) << r.imageType << project.display.bakerFormat() << r.name << c << bin;
            if (r.rle) args << "--rle";
        }
        const Run run = runBaker(baker, args);
        if (!run.ok) {
            rep.errors << QObject::tr("Baking “%1” failed: %2").arg(r.name, run.out);
            continue;
        }
        baked.insert(r.name, bin);
        rep.log << QObject::tr("Baked %1 (%2, %3 bytes)").arg(r.name, r.kind == Resource::Kind::Font ? "font" : "image")
                       .arg(QFileInfo(bin).size());
    }
    if (!rep.errors.isEmpty()) return rep;

    // 2. Pack each memory.
    static const QRegularExpression line(QStringLiteral("^(\\S+)\\s+0x([0-9A-Fa-f]+)\\s+(\\d+) bytes"), QRegularExpression::MultilineOption);
    for (const MemoryRegion &m : project.memories) {
        MemoryUse use;
        use.name = m.name;
        use.base = m.base;
        use.capacity = m.size;
        use.binPath = QDir(outDir).filePath(m.name + QStringLiteral(".bin"));

        const QString manifest = QDir(objDir).filePath(m.name + QStringLiteral(".manifest"));
        QFile mf(manifest);
        int count = 0;
        if (mf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream ts(&mf);
            for (const Resource &r : project.resources)
                if (r.memory == m.name) { ts << r.name << ' ' << baked.value(r.name) << '\n'; ++count; }
        }
        mf.close();

        const QString header = QDir(objDir).filePath(m.name + QStringLiteral("_pack.h"));
        const Run run = runBaker(baker, { "pack", manifest, use.binPath, header, "--align", QString::number(m.align),
                                          "--base", hex32(m.base).chopped(1) });
        if (!run.ok) {
            rep.errors << QObject::tr("Packing “%1” failed: %2").arg(m.name, run.out);
            continue;
        }
        quint32 end = 0;
        auto it = line.globalMatch(run.out);
        while (it.hasNext()) {
            const auto mt = it.next();
            PlacedAsset a;
            a.name = mt.captured(1);
            for (const Resource &r : project.resources)      // mg_bake prints names in upper case
                if (r.name.compare(a.name, Qt::CaseInsensitive) == 0) a.name = r.name;
            a.memory = m.name;
            a.address = mt.captured(2).toUInt(nullptr, 16);
            a.size = mt.captured(3).toUInt();
            end = qMax(end, a.address - m.base + a.size);
            rep.assets.append(a);
        }
        use.used = end;
        rep.memories.append(use);
        rep.log << QObject::tr("Packed %1: %2 assets, %3 of %4 bytes → %5")
                       .arg(m.name).arg(count).arg(use.used).arg(m.size).arg(use.binPath);
        if (use.overflow())
            rep.errors << QObject::tr("The memory “%1” is %2 bytes too small.").arg(m.name).arg(use.used - m.size);
        else if (use.used > m.size - m.size / 10)
            rep.warnings << QObject::tr("The memory “%1” is more than 90%% full.").arg(m.name);
    }

    // 3. Write assets.h.
    rep.headerPath = QDir(outDir).filePath(QStringLiteral("assets.h"));
    QFile hf(rep.headerPath);
    if (!hf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        rep.errors << QObject::tr("Could not write %1.").arg(rep.headerPath);
        return rep;
    }
    QTextStream h(&hf);
    h << "/* Generated by mgui Studio from " << QFileInfo(project.path()).fileName() << ". Do not edit. */\n"
      << "#ifndef MG_PROJECT_ASSETS_H\n#define MG_PROJECT_ASSETS_H\n\n#include \"mgui/mgui.h\"\n\n"
      << "#define MG_PROJECT_WIDTH " << project.display.width << "\n"
      << "#define MG_PROJECT_HEIGHT " << project.display.height << "\n\n";
    for (const MemoryRegion &m : project.memories)
        h << "/* Program " << m.name << ".bin at this address. */\n"
          << "#define MG_MEM_" << m.name.toUpper() << "_BASE " << hex32(m.base) << "\n"
          << "#define MG_MEM_" << m.name.toUpper() << "_SIZE " << m.size << "u\n";
    h << "\n";
    for (const PlacedAsset &a : rep.assets) {
        const MemoryRegion *m = project.memory(a.memory);
        const QString N = a.name.toUpper();
        h << "#define MG_ASSET_" << N << "_ADDR " << hex32(a.address) << "\n"
          << "#define MG_ASSET_" << N << "_SIZE " << a.size << "u\n";
        // Ready to use as the initializer of an mg_font_t or an mg_image_t.
        if (m && m->kind == MemoryRegion::Kind::Mapped)
            h << "#define MG_ASSET_" << N << " MG_ASSET_MEM((const uint8_t *)" << hex32(a.address) << ")\n\n";
        else
            h << "#define MG_ASSET_" << N << " MG_ASSET_EXT(" << hex32(a.address) << ")\n\n";
    }
    h << "#endif\n";
    hf.close();
    rep.log << QObject::tr("Wrote %1").arg(rep.headerPath);

    rep.ok = rep.errors.isEmpty();
    return rep;
}

}  // namespace Exporter
