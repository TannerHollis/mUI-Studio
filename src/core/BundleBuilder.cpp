#include "core/BundleBuilder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <array>

#include "core/Exporter.h"
#include "core/XmlIO.h"

extern "C" {
#include "mg_rt_pack.h"
#include "mgui/mg_bundle.h"
#include "mg_sc.h"
#include "mg_sc_xml.h"
}

namespace {

const char *const kSection[MG_BUNDLE_SECTIONS] = { "screens", "scripts", "fonts", "images" };

struct Item {
    QByteArray name, data;
    int kind = 0, section = 0;
    int screen = 0;             // for a screen with scripts: its number in the compiler
};

QString macroPart(const QString &name)
{
    QString out;
    for (QChar c : name.toUpper()) out += (c.unicode() < 128 && (c.isLetterOrNumber() || c == QLatin1Char('_'))) ? c : QLatin1Char('_');
    return out.isEmpty() ? QStringLiteral("SCREEN") : out;
}

QString hex32(quint32 v) { return QStringLiteral("0x%1u").arg(v, 8, 16, QLatin1Char('0')); }

// The scripts of the typed language in a screen, in document order: the name of each, and its text.
void typedScripts(const Node *n, QList<QPair<QString, QByteArray>> *out)
{
    if (n->tag == QLatin1String("script") && n->attr(QStringLiteral("type")) == QLatin1String("mgs"))
        out->append({ n->attr(QStringLiteral("name"), QStringLiteral("script %1").arg(out->size() + 1)), n->text.toUtf8() });
    for (const Node *c : n->children) typedScripts(c, out);
}

// The scripts of the project, ready to compile.
struct Program {
    QList<QByteArray> names, texts, screenNames;
    QList<int> screens;                 // 0 for the global script
    mg_sc_elements_t elements{};
    ~Program() { mg_sc_elements_free(&elements); }
    void add(const QString &name, const QByteArray &text, int screen, const QString &screenName = {})
    {
        names << name.toUtf8();
        texts << text;
        screens << screen;
        screenNames << screenName.toUtf8();
    }
};

// Compiles the program into `image`. Problems go to the report.
void compile(const Program &program, const QByteArray &board, BundleReport &rep, QByteArray *image)
{
    QList<mg_sc_source_t> units;
    for (int i = 0; i < program.texts.size(); ++i)
        units << mg_sc_source_t{ program.names[i].constData(), program.texts[i].constData(), size_t(program.texts[i].size()), 1,
                                 program.screens[i], program.screens[i] ? program.screenNames[i].constData() : nullptr };
    const mg_sc_source_t boardUnit{ "board", board.constData(), size_t(board.size()), 1, 0, nullptr };
    mg_sc_input_t in{};
    in.units = units.constData();
    in.unit_count = size_t(units.size());
    in.board = board.isEmpty() ? nullptr : &boardUnit;
    in.elements = program.elements.list;
    in.element_count = program.elements.count;
    mg_sc_result_t result{};
    mg_sc_compile(&in, &result);
    for (size_t i = 0; i < result.diag_count; ++i) {
        const mg_sc_diag_t &d = result.diags[i];
        const QString where = d.unit == MG_SC_UNIT_BOARD ? QObject::tr("board declarations") : QString::fromUtf8(program.names.value(d.unit));
        (d.warning ? rep.warnings : rep.errors) << QObject::tr("%1, line %2: %3").arg(where).arg(d.line).arg(QString::fromUtf8(d.message));
    }
    if (!result.error_count && result.image) *image = QByteArray(reinterpret_cast<const char *>(result.image), qsizetype(result.size));
    mg_sc_result_free(&result);
}

// The writer takes only powers of 2, from 4 to 1 MB.
quint32 powerOfTwo(quint32 v)
{
    quint32 p = 4;
    while (p < v && p < 0x100000u) p *= 2;
    return p;
}

bool bake(const Project &project, const Resource &r, const QString &dir, QByteArray *out, QString *why)
{
    const QString bin = QDir(dir).filePath(r.name + QStringLiteral(".bin"));
    QProcess p;
    p.start(Exporter::bakerPath(), Exporter::bakerArguments(r, project.resolve(r.source), project.display.bakerFormat(),
                                                            QDir(dir).filePath(r.name + QStringLiteral(".c")), bin));
    const bool done = p.waitForStarted(5000) && p.waitForFinished(60000);
    QFile f(bin);
    if (done && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && f.open(QIODevice::ReadOnly)) {
        *out = f.readAll();
        return true;
    }
    *why = QString::fromLocal8Bit(p.readAllStandardOutput() + p.readAllStandardError()).trimmed();
    if (why->isEmpty()) *why = p.errorString();
    return false;
}

// One C array that starts on a multiple of 4 bytes, with a macro that says where it goes.
QByteArray cArray(const QString &name, const uint8_t *data, uint32_t size)
{
    const QString macro = QStringLiteral("MGUI_%1_SECTION").arg(name.toUpper());
    QString s = QStringLiteral("#ifndef %1\n#define %1\n#endif\n%1 static const union {\n    uint8_t bytes[%2];\n    uint32_t align;\n} mgui_%3 = { {")
                    .arg(macro).arg(size).arg(name);
    for (uint32_t i = 0; i < size; ++i) {
        if (i % 16 == 0) s += QStringLiteral("\n   ");
        s += QStringLiteral(" 0x%1,").arg(data[i], 2, 16, QLatin1Char('0'));
    }
    return (s + QStringLiteral("\n} };\n\n")).toUtf8();
}

// How code names a block that the memory holds.
QString assetAt(const Project &project, const QString &memory, quint32 address)
{
    const MemoryRegion *m = project.memory(memory);
    return m && m->kind == MemoryRegion::Kind::Mapped ? QStringLiteral("MG_ASSET_MEM((const uint8_t *)%1)").arg(hex32(address))
                                                      : QStringLiteral("MG_ASSET_EXT(%1)").arg(hex32(address));
}

const char *const kStorageStub = R"(/* The storage driver of your board, for the memories that the CPU can't read.
 * mgui Studio wrote this file once and doesn't change it again. Fill it in, and
 * call `mgui_storage_start()` before you open the bundle. */
#include "mgui/mgui.h"

static void read_async(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    (void)addr;
    (void)dst;
    (void)len;
    /* TODO: start reading `len` bytes at `addr` into `dst`. When they have
     * arrived, call mg_storage_read_done(). */
    mg_storage_read_failed();
}

bool mgui_storage_start(void)
{
    static const mg_storage_t driver = { read_async, NULL, NULL, NULL, 0 };
    return mg_storage_init(&driver, 4096);
}
)";

}  // namespace

namespace BundleBuilder {

BundleReport run(const Project &project)
{
    BundleReport rep;
    if (!project.isOpen()) rep.errors << QObject::tr("There is no project open.");
    rep.errors << project.validate();
    if (!project.resources.isEmpty() && !QFileInfo::exists(Exporter::bakerPath()))
        rep.errors << QObject::tr("The baker isn't there: %1").arg(Exporter::bakerPath());
    if (!rep.errors.isEmpty()) return rep;
    rep.outputDir = QDir(project.resolve(project.outputDir)).filePath(QStringLiteral("bundle"));

    // 1. Collect the entries.
    QList<Item> items;
    QHash<QString, QString> macros;
    std::array<quint32, MG_BUNDLE_SECTIONS> align{ 4, 4, 4, 4 };
    Program program;
    int scripted = 0;                   // screens that have scripts
    bool tinyScript = false;
    auto readText = [&](const QString &relative, QByteArray *out) {
        if (relative.isEmpty()) return;
        QFile f(project.resolve(relative));
        if (f.open(QIODevice::ReadOnly)) *out = f.readAll();
        else rep.errors << QObject::tr("Could not read %1.").arg(relative);
    };
    QByteArray global, board;
    readText(project.globalScript, &global);
    readText(project.boardFile, &board);
    if (!global.isEmpty()) program.add(QObject::tr("global script"), global, 0);
    for (const QString &screen : project.screens) {
        const QString name = QFileInfo(screen).completeBaseName(), part = macroPart(name);
        if (macros.contains(part)) {
            rep.errors << QObject::tr("The screens “%1” and “%2” would both be MGUI_SCREEN_%3. Rename one of them.").arg(macros.value(part), screen, part);
            continue;
        }
        macros.insert(part, screen);
        QFile f(project.resolve(screen));
        if (!f.open(QIODevice::ReadOnly)) {
            rep.errors << QObject::tr("Could not read the screen %1.").arg(screen);
            continue;
        }
        QByteArray doc = f.readAll();
        int number = 0;
        const XmlResult xml = XmlIO::parse(QString::fromUtf8(doc));
        if (!xml.ok()) {
            rep.errors << QObject::tr("%1, line %2: %3").arg(screen).arg(xml.errorLine).arg(xml.error);
            continue;
        }
        QList<QPair<QString, QByteArray>> scripts;
        typedScripts(xml.root.get(), &scripts);
        tinyScript = tinyScript || (doc.contains("<script") && scripts.isEmpty());
        if (!scripts.isEmpty()) {
            if (++scripted > 255) {
                rep.errors << QObject::tr("More than 255 screens have scripts.");
                break;
            }
            number = scripted;
            for (const auto &s : scripts) program.add(QObject::tr("%1, script “%2”").arg(name, s.first), s.second, number, name);
            if (!mg_sc_elements_from_xml(doc.constData(), size_t(doc.size()), number, &program.elements))
                rep.errors << QObject::tr("%1, line %2: %3").arg(screen).arg(program.elements.line).arg(QString::fromUtf8(program.elements.error));
        }
        if (project.packDocuments) {
            QByteArray out(int(mg_rt_pack_bound(size_t(doc.size()))), 0);
            const size_t n = mg_rt_pack(reinterpret_cast<const uint8_t *>(doc.constData()), size_t(doc.size()),
                                        reinterpret_cast<uint8_t *>(out.data()), 10);
            if (!n) {
                rep.errors << QObject::tr("Could not pack %1.").arg(screen);
                continue;
            }
            out.resize(int(n));
            doc = out;
        }
        items << Item{ name.toUtf8(), doc, MG_BUNDLE_XML, MG_SECTION_SCREENS, number };
    }
    if (const MemoryRegion *m = project.memory(project.documentMemory)) align[MG_SECTION_SCREENS] = powerOfTwo(m->align);
    QTemporaryDir obj;
    for (const Resource &r : project.resources) {
        const bool font = r.kind == Resource::Kind::Font;
        const int section = font ? MG_SECTION_FONTS : MG_SECTION_IMAGES;
        QByteArray data;
        QString why;
        if (!bake(project, r, obj.path(), &data, &why)) {
            rep.errors << QObject::tr("Baking “%1” failed: %2").arg(r.name, why);
            continue;
        }
        items << Item{ r.name.toUtf8(), data, font ? MG_BUNDLE_FONT : MG_BUNDLE_IMAGE, section };
        if (const MemoryRegion *m = project.memory(r.memory)) align[section] = qMax(align[section], powerOfTwo(m->align));
    }
    if (!program.texts.isEmpty() && rep.errors.isEmpty()) {
        QByteArray code;
        compile(program, board, rep, &code);
        if (!code.isEmpty()) items << Item{ "main", code, MG_BUNDLE_SCRIPT, MG_SECTION_SCRIPTS };
        if (tinyScript)
            rep.warnings << QObject::tr("The runtime runs one script engine, so the scripts that aren't of type “mgs” don't run.");
    }
    // The C that joins the firmware to the board declarations.
    QByteArray apiHeader, apiSource;
    if (!board.isEmpty() && rep.errors.isEmpty()) {
        const mg_sc_source_t unit{ "board", board.constData(), size_t(board.size()), 1, 0, nullptr };
        mg_sc_board_api_t api{};
        if (mg_sc_board_api(&unit, &api)) {
            apiHeader = api.header;
            apiSource = api.source;
        } else {
            for (size_t i = 0; i < api.result.diag_count; ++i)
                rep.errors << QObject::tr("board declarations, line %1: %2").arg(api.result.diags[i].line).arg(QString::fromUtf8(api.result.diags[i].message));
        }
        mg_sc_board_api_free(&api);
    }
    if (!rep.errors.isEmpty()) return rep;

    // 2. Lay them out.
    QList<mg_bundle_item_t> raw;
    for (const Item &i : items)
        raw << mg_bundle_item_t{ i.name.constData(), uint8_t(i.kind), uint8_t(i.section), i.data.constData(), uint32_t(i.data.size()), uint8_t(i.screen) };
    mg_bundle_image_t image;
    if (!mg_bundle_write(raw.constData(), size_t(raw.size()), align.data(), &image)) {
        rep.errors << QObject::tr("Could not make the bundle: %1").arg(QString::fromUtf8(image.error));
        mg_bundle_free(&image);
        return rep;
    }

    // 3. Say where each block of the binary output goes. The blocks that share a memory follow each other from its base.
    const BundleSettings &set = project.bundle;
    QList<const uint8_t *> blockData;
    QHash<QString, quint64> used;
    auto place = [&](const QString &name, const QString &file, const QString &memory, const uint8_t *data, uint32_t size) {
        BundleBlock b{ name, file, memory, 0, size };
        if (const MemoryRegion *m = project.memory(memory)) {
            const quint32 a = powerOfTwo(m->align);
            const quint64 at = (used.value(memory) + a - 1) / a * a;
            b.address = quint32(m->base + at);
            used.insert(memory, at + size);
        }
        rep.blocks << b;
        blockData << data;
    };
    if (!set.split) {
        place(QStringLiteral("ui"), QStringLiteral("bin/ui.bin"), set.memory, image.file, image.file_size);
    } else {
        auto memoryOf = [&](const QString &m) { return m.isEmpty() ? set.memory : m; };
        place(QStringLiteral("table"), QStringLiteral("bin/ui_table.bin"), set.memory, image.table, image.table_size);
        for (int i = 0; i < MG_BUNDLE_SECTIONS; ++i)
            if (image.section_size[i])
                place(QString::fromLatin1(kSection[i]), QStringLiteral("bin/ui_%1.bin").arg(kSection[i]), memoryOf(set.sectionMemory[i]),
                      image.section[i], image.section_size[i]);
        for (const BundleBlock &b : rep.blocks)
            if (b.memory.isEmpty())
                rep.errors << QObject::tr("Choose a memory for the %1 of the bundle, in the project properties.").arg(b.name);
    }
    for (auto it = used.cbegin(); it != used.cend(); ++it)
        if (const MemoryRegion *m = project.memory(it.key()); m && it.value() > m->size)
            rep.errors << QObject::tr("The memory “%1” is %2 bytes too small for the bundle.").arg(it.key()).arg(it.value() - m->size);
    if (!rep.errors.isEmpty()) {
        mg_bundle_free(&image);
        return rep;
    }

    // 4. Write the files.
    const QDir out(rep.outputDir);
    auto write = [&](const QString &file, const QByteArray &data) {
        QDir().mkpath(QFileInfo(out.filePath(file)).path());
        QSaveFile f(out.filePath(file));
        if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit()) rep.files << file;
        else rep.errors << QObject::tr("Could not write %1.").arg(out.filePath(file));
    };
    // A section that was split off before must not stay when it is no longer part of the bundle.
    for (const char *stale : { "ui", "ui_table", "ui_screens", "ui_scripts", "ui_fonts", "ui_images" })
        QFile::remove(out.filePath(QStringLiteral("bin/%1.bin").arg(QLatin1String(stale))));

    const QString from = QStringLiteral("/* Generated by mgui Studio from %1. Do not edit. */\n").arg(QFileInfo(project.path()).fileName());
    QString names;
    for (const QString &screen : project.screens) {
        const QString name = QFileInfo(screen).completeBaseName();
        names += QStringLiteral("#define MGUI_SCREEN_%1 \"%2\"\n").arg(macroPart(name), name);
    }

    QString bin = from + QStringLiteral("#ifndef MGUI_UI_BUNDLE_H\n#define MGUI_UI_BUNDLE_H\n\n#include \"mgui/mg_bundle.h\"\n\n") + names + QLatin1Char('\n');
    bool external = false;
    for (int i = 0; i < rep.blocks.size(); ++i) {
        const BundleBlock &b = rep.blocks[i];
        write(b.file, QByteArray(reinterpret_cast<const char *>(blockData[i]), qsizetype(b.size)));
        const QString N = b.name.toUpper();
        if (!b.memory.isEmpty()) {
            const MemoryRegion *m = project.memory(b.memory);
            external = external || m->kind == MemoryRegion::Kind::External;
            bin += QStringLiteral("/* Program %1 at this address, in %2. */\n#define MGUI_%3_ADDR %4\n")
                       .arg(QFileInfo(b.file).fileName(), b.memory, N, hex32(b.address));
        }
        bin += QStringLiteral("#define MGUI_%1_SIZE %2u\n").arg(N).arg(b.size);
        if (!b.memory.isEmpty() && !set.split)
            bin += QStringLiteral("\n/* mg_asset_t file = MGUI_UI_FILE; then mg_bundle_open(&ui, &file). */\n#define MGUI_UI_FILE %1\n")
                       .arg(assetAt(project, b.memory, b.address));
    }
    if (set.split) {
        bin += QStringLiteral("\n/* For mg_rt_set_bundle(). It is defined in ui_bundle.c. */\nextern const mg_bundle_t mgui_ui;\n");
        QString c = from + QStringLiteral("#include \"ui_bundle.h\"\n\nconst mg_bundle_t mgui_ui = {\n");
        QString sections;
        for (int i = 0; i < MG_BUNDLE_SECTIONS; ++i) {
            QString at = QStringLiteral("MG_ASSET_EXT(0)");         // empty
            for (const BundleBlock &b : rep.blocks)
                if (b.name == QLatin1String(kSection[i])) at = assetAt(project, b.memory, b.address);
            sections += QStringLiteral("        %1,\n").arg(at);
        }
        c += QStringLiteral("    %1,\n    {\n%2    },\n};\n").arg(assetAt(project, rep.blocks[0].memory, rep.blocks[0].address), sections);
        write(QStringLiteral("bin/ui_bundle.c"), c.toUtf8());
    } else {
        QFile::remove(out.filePath(QStringLiteral("bin/ui_bundle.c")));
    }
    write(QStringLiteral("bin/ui_bundle.h"), (bin + QStringLiteral("\n#endif\n")).toUtf8());
    if (external && !QFileInfo::exists(out.filePath(QStringLiteral("bin/mgui_storage.c"))))
        write(QStringLiteral("bin/mgui_storage.c"), kStorageStub);

    const QString header = from + QStringLiteral("#ifndef MGUI_BUNDLE_DATA_H\n#define MGUI_BUNDLE_DATA_H\n\n#include \"mgui/mg_bundle.h\"\n\n") + names +
                           QStringLiteral("\n/* For mg_rt_set_bundle(). */\nextern const mg_bundle_t mgui_ui;\n\n#endif\n");
    write(QStringLiteral("c/mgui_bundle.h"), header.toUtf8());
    QByteArray c = (from + QStringLiteral("/* To place an array, define its MGUI_..._SECTION macro when you compile this file. */\n"
                                          "#include \"mgui_bundle.h\"\n\n")).toUtf8();
    c += cArray(QStringLiteral("table"), image.table, image.table_size);
    QString sections;
    for (int i = 0; i < MG_BUNDLE_SECTIONS; ++i) {
        if (image.section_size[i]) c += cArray(QString::fromLatin1(kSection[i]), image.section[i], image.section_size[i]);
        sections += image.section_size[i] ? QStringLiteral("        MG_ASSET_MEM(mgui_%1.bytes),\n").arg(kSection[i])
                                          : QStringLiteral("        MG_ASSET_EXT(0),\n");
    }
    c += QStringLiteral("const mg_bundle_t mgui_ui = {\n    MG_ASSET_MEM(mgui_table.bytes),\n    {\n%1    },\n};\n").arg(sections).toUtf8();
    write(QStringLiteral("c/mgui_bundle.c"), c);
    for (const char *old : { "board_api.h", "board_api.c" }) QFile::remove(out.filePath(QLatin1String(old)));
    if (!apiSource.isEmpty()) {
        write(QStringLiteral("board_api.h"), apiHeader);
        write(QStringLiteral("board_api.c"), apiSource);
    }
    mg_bundle_free(&image);
    rep.ok = rep.errors.isEmpty();
    return rep;
}

}  // namespace BundleBuilder
