#include "mui/mui_bundle.h"
#include "core/Exporter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTextStream>

extern "C" {
#include "mui_rt_pack.h"
}
#include <QRegularExpression>
#include <QTextStream>

namespace {
// The part of a macro name that a screen gives: letters, digits and underscores, in capitals. A screen name may be
// called "main-menu" or "my screen", which a macro name can't hold.
QString macroPart(const QString &screenName)
{
    QString out;
    for (QChar c : screenName.toUpper()) out += (c.unicode() < 128 && (c.isLetterOrNumber() || c == QLatin1Char('_'))) ? c : QLatin1Char('_');
    return out.isEmpty() ? QStringLiteral("SCREEN") : out;
}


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

quint32 alignUp(quint32 v, quint32 a) { return a ? (v + a - 1) / a * a : v; }

}  // namespace

namespace Exporter {

QString bakerPath()
{
    const QByteArray env = qgetenv("MUI_BAKE");
    if (!env.isEmpty()) return QString::fromLocal8Bit(env);
    QString p = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("mui_bake"));
#ifdef Q_OS_WIN
    p += QStringLiteral(".exe");
#endif
    return p;
}

// Writes each screen as a document at the end of a memory's .bin, packed if the project says so. `end` is where
// the assets end, and the function returns where the documents end.
quint32 appendDocuments(const Project &project, const MemoryRegion &m, const QString &binPath, quint32 end, ExportReport &rep)
{
    QFile bin(binPath);
    if (!bin.open(QIODevice::ReadWrite)) {
        rep.errors << QObject::tr("Could not add the documents to %1.").arg(binPath);
        return end;
    }
    quint32 pos = end;
    qint64 savedTotal = 0, originalTotal = 0;
    QHash<QString, QString> macros;                 // MUI_DOC_<name> to the screen that owns it
    for (const QString &screen : project.screens) {
        const QString part = macroPart(screen);
        if (macros.contains(part)) {
            rep.errors << QObject::tr("The screens “%1” and “%2” would both be MUI_DOC_%3. Rename one of them, using different letters or digits.").arg(macros.value(part), screen, part);
            continue;
        }
        macros.insert(part, screen);
        const QByteArray doc = project.screenXml(screen).toUtf8();
        QByteArray stored = doc;
        bool packed = false;
        if (project.packDocuments) {
            QByteArray out(int(mui_rt_pack_bound(size_t(doc.size()))), 0);
            const size_t n = mui_rt_pack(reinterpret_cast<const uint8_t *>(doc.constData()), size_t(doc.size()),
                                         reinterpret_cast<uint8_t *>(out.data()), 10);
            if (!n) {
                rep.errors << QObject::tr("Could not pack %1.").arg(screen);
                continue;
            }
            out.resize(int(n));
            // The encoder stores a document that it can't shrink, with the header and the method set to stored.
            stored = out;
            packed = true;
        }
        pos = alignUp(pos, m.align);
        bin.seek(pos);
        bin.write(stored);
        PlacedDocument d;
        d.name = screen;
        d.memory = m.name;
        d.address = m.base + pos;
        d.originalSize = quint32(doc.size());
        d.storedSize = quint32(stored.size());
        d.packed = packed;
        rep.documents.append(d);
        pos += d.storedSize;
        originalTotal += d.originalSize;
        savedTotal += qint64(d.originalSize) - d.storedSize;
        rep.log << (packed ? QObject::tr("Document %1: %2 bytes packed to %3 (%4%)").arg(d.name).arg(d.originalSize).arg(d.storedSize).arg(100 * d.storedSize / qMax<quint32>(1, d.originalSize))
                           : QObject::tr("Document %1: %2 bytes").arg(d.name).arg(d.originalSize));
    }
    if (project.packDocuments && originalTotal) {
        rep.log << QObject::tr("Documents: %1 bytes packed to %2 bytes, %3 saved. The loader takes about %4 bytes of flash.")
                       .arg(originalTotal).arg(originalTotal - savedTotal).arg(savedTotal).arg(kPackedLoaderBytes);
        if (savedTotal <= kPackedLoaderBytes)
            rep.warnings << QObject::tr("Packing isn't worth it here: it saves %1 bytes, and the loader that reads a packed document costs about %2 bytes of flash. "
                                        "It pays off above about %3 bytes of documents.")
                                .arg(savedTotal).arg(kPackedLoaderBytes).arg(kPackedBreakEvenBytes);
    }
    bin.close();
    return pos;
}

QStringList bakerArguments(const Resource &r, const QString &sourcePath, const QString &bakerFormat, const QString &c, const QString &bin)
{
    QStringList args;
    if (r.kind == Resource::Kind::Font) {
        args << "font" << sourcePath << QString::number(r.fontSize) << QString::number(r.bpp) << r.name << c << bin << "--ranges" << r.ranges;
        if (r.kerning) args << "--kern";
    } else {
        args << "image" << sourcePath << r.imageType << bakerFormat << r.name << c << bin;
        if (r.rle) args << "--rle";
    }
    return args;
}

ExportReport run(const Project &project, bool mappedData)
{
    const auto skip = [&](const Resource &r) {
        const MemoryRegion *m = project.memory(r.memory);
        return r.kind == Resource::Kind::Data && !mappedData && m && m->kind == MemoryRegion::Kind::Mapped;
    };
    ExportReport rep;
    rep.errors = project.validate();
    if (!project.isOpen()) rep.errors.prepend(QObject::tr("There is no project open."));
    const QString baker = bakerPath();
    if (!QFileInfo::exists(baker)) rep.errors << QObject::tr("The baker isn't there: %1").arg(baker);
    if (!rep.errors.isEmpty()) return rep;
    if (const QString w = project.assetsWarning(); !w.isEmpty()) rep.warnings << w;

    const QString outDir = project.resolve(project.outputDir);
    const QString objDir = QDir(outDir).filePath(QStringLiteral("obj"));
    QDir().mkpath(objDir);
    rep.outputDir = outDir;

    // 1. Bake every resource.
    QHash<QString, QString> baked;          // resource name -> baked file
    for (const Resource &r : project.resources) {
        if (skip(r)) continue;
        const QString bin = QDir(objDir).filePath(r.name + QStringLiteral(".bin"));
        const QString c = QDir(objDir).filePath(r.name + QStringLiteral(".c"));
        if (r.kind == Resource::Kind::Data) {                 // as it is, then its CRC
            QFile in(project.resolve(r.source)), out(bin);
            if (!in.open(QIODevice::ReadOnly)) {
                rep.errors << QObject::tr("Could not read %1.").arg(r.source);
                continue;
            }
            QByteArray bytes = in.readAll();
            const quint32 crc = mui_bundle_data_crc(bytes.constData(), uint32_t(bytes.size()));
            for (int i = 0; i < 4; ++i) bytes.append(char(crc >> (8 * i)));
            if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size()) {
                rep.errors << QObject::tr("Could not write %1.").arg(bin);
                continue;
            }
            baked.insert(r.name, bin);
            rep.log << QObject::tr("Copied %1 (data, %2 bytes)").arg(r.name).arg(bytes.size());
            continue;
        }
        const Run run = runBaker(baker, bakerArguments(r, project.resolve(r.source), project.display.bakerFormat(), c, bin));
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
            for (const Resource &r : project.resources)      // the baker packs fonts and images only
                if (r.memory == m.name && r.kind != Resource::Kind::Data) { ts << r.name << " \"" << baked.value(r.name) << "\"\n"; ++count; }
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
            for (const Resource &r : project.resources)      // mui_bake prints names in upper case
                if (r.name.compare(a.name, Qt::CaseInsensitive) == 0) a.name = r.name;
            a.memory = m.name;
            a.address = mt.captured(2).toUInt(nullptr, 16);
            a.size = mt.captured(3).toUInt();
            end = qMax(end, a.address - m.base + a.size);
            rep.assets.append(a);
        }
        // Data goes after them, as it is.
        QFile packedBin(use.binPath);
        for (const Resource &r : project.resources) {
            if (r.memory != m.name || r.kind != Resource::Kind::Data || skip(r)) continue;
            QFile in(baked.value(r.name));
            if (!in.open(QIODevice::ReadOnly) || (!packedBin.isOpen() && !packedBin.open(QIODevice::ReadWrite))) {
                rep.errors << QObject::tr("Could not add %1 to %2.").arg(r.name, use.binPath);
                continue;
            }
            const QByteArray bytes = in.readAll();
            end = alignUp(end, m.align);
            packedBin.seek(end);
            packedBin.write(bytes);
            rep.assets.append({ r.name, m.name, m.base + end, quint32(bytes.size()) });
            end += quint32(bytes.size());
            ++count;
        }
        packedBin.close();
        if (m.name == project.documentMemory) end = appendDocuments(project, m, use.binPath, end, rep);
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
    h << "/* Generated by mUI Studio from " << QFileInfo(project.path()).fileName() << ". Do not edit. */\n"
      << "#ifndef MUI_PROJECT_ASSETS_H\n#define MUI_PROJECT_ASSETS_H\n\n#include \"mui/mui.h\"\n\n"
      << "#define MUI_PROJECT_WIDTH " << project.display.width << "\n"
      << "#define MUI_PROJECT_HEIGHT " << project.display.height << "\n\n";
    for (const MemoryRegion &m : project.memories)
        h << "/* Program " << m.name << ".bin at this address. */\n"
          << "#define MUI_MEM_" << m.name.toUpper() << "_BASE " << hex32(m.base) << "\n"
          << "#define MUI_MEM_" << m.name.toUpper() << "_SIZE " << m.size << "u\n";
    h << "\n";
    for (const PlacedAsset &a : rep.assets) {
        const MemoryRegion *m = project.memory(a.memory);
        const QString N = a.name.toUpper();
        h << "#define MUI_ASSET_" << N << "_ADDR " << hex32(a.address) << "\n"
          << "#define MUI_ASSET_" << N << "_SIZE " << a.size << "u\n";
        // Ready to use as the initializer of an mui_font_t or an mui_image_t.
        if (m && m->kind == MemoryRegion::Kind::Mapped)
            h << "#define MUI_ASSET_" << N << " MUI_ASSET_MEM((const uint8_t *)" << hex32(a.address) << ")\n\n";
        else
            h << "#define MUI_ASSET_" << N << " MUI_ASSET_EXT(" << hex32(a.address) << ")\n\n";
    }
    for (const PlacedDocument &d : rep.documents) {
        const MemoryRegion *m = project.memory(d.memory);
        const QString N = macroPart(d.name);
        h << "/* The screen \"" << QString(d.name).replace("*/", "* /") << "\" as a " << (d.packed ? "packed document. Load it with mui_rt_load_packed(), and pass MUI_DOC_" + N + "_SIZE as the size." : QString("plain document, for mui_rt_load().")) << " */\n"
          << "#define MUI_DOC_" << N << "_ADDR " << hex32(d.address) << "\n"
          << "#define MUI_DOC_" << N << "_SIZE " << d.storedSize << "u\n"
          << "#define MUI_DOC_" << N << "_ORIGINAL_SIZE " << d.originalSize << "u\n";
        if (m && m->kind == MemoryRegion::Kind::Mapped)
            h << "#define MUI_DOC_" << N << " MUI_ASSET_MEM((const uint8_t *)" << hex32(d.address) << ")\n\n";
        else
            h << "#define MUI_DOC_" << N << " MUI_ASSET_EXT(" << hex32(d.address) << ")\n\n";
    }
    h << "#endif\n";
    hf.close();
    rep.log << QObject::tr("Wrote %1").arg(rep.headerPath);

    rep.ok = rep.errors.isEmpty();
    return rep;
}

}  // namespace Exporter
