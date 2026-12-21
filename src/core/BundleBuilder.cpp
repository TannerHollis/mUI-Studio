// SPDX-License-Identifier: GPL-3.0-only
// The text that this file writes into a user's project is also offered under Apache-2.0 (see templates/README.md).
#include "core/Schema.h"
#include "core/BundleBuilder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <array>
#include <cstdlib>

#include "core/Exporter.h"
#include "core/RuntimeNeeds.h"
#include "core/ScriptStarter.h"
#include "core/PoolEstimate.h"
#include "core/Templates.h"
#include "core/TargetProfile.h"
#include "core/ScriptProgram.h"
#include "core/XmlIO.h"

extern "C" {
#include "mui/mui_bundle.h"
}

namespace {

const char *const kSection[MUI_BUNDLE_SECTIONS] = { "screens", "scripts", "fonts", "images", "data" };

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

// Compiles the program into `image`. Problems go to the report.
void compile(ScriptProgram &program, BundleReport &rep, QByteArray *image)
{
    const mui_sc_input_t in = program.input();
    mui_sc_result_t result{};
    mui_sc_compile(&in, &result);
    for (size_t i = 0; i < result.diag_count; ++i)
        (result.diags[i].warning ? rep.warnings : rep.errors) << program.describe(result.diags[i]);
    if (!result.error_count && result.image) *image = QByteArray(reinterpret_cast<const char *>(result.image), qsizetype(result.size));
    mui_sc_result_free(&result);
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
    const QString macro = QStringLiteral("MUI_%1_SECTION").arg(name.toUpper());
    QString s = QStringLiteral("#ifndef %1\n#define %1\n#endif\n%1 static const union {\n    uint8_t bytes[%2];\n    uint32_t align;\n} mui_%3 = { {")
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
    return m && m->kind == MemoryRegion::Kind::Mapped ? QStringLiteral("MUI_ASSET_MEM((const uint8_t *)%1)").arg(hex32(address))
                                                      : QStringLiteral("MUI_ASSET_EXT(%1)").arg(hex32(address));
}

}  // namespace

namespace BundleBuilder {

BundleReport run(const Project &project)
{
    BundleReport rep;
    if (!project.isOpen()) rep.errors << QObject::tr("There is no project open.");
    rep.errors << project.validate();
    for (const Targets::Violation &v : Targets::violations(project)) rep.errors << v.text;
    if (!project.resources.isEmpty() && !QFileInfo::exists(Exporter::bakerPath()))
        rep.errors << QObject::tr("The baker isn't there: %1").arg(Exporter::bakerPath());
    if (!rep.errors.isEmpty()) return rep;
    rep.outputDir = QDir(project.resolve(project.outputDir)).filePath(QStringLiteral("bundle"));
    if (const QString w = project.assetsWarning(); !w.isEmpty()) rep.warnings << w;

    // 1. Collect the entries.
    QList<Item> items;
    QHash<QString, QString> macros;
    std::array<quint32, MUI_BUNDLE_SECTIONS> align{ 4, 4, 4, 4, 4 };
    ScriptProgram program;
    program.setAssets(project.dataNames());
    program.setNoFloat(project.noFloat);
    // The compiler checks each screen against the profile, and the scripts follow the same rule.
    Targets::CompilerProfile profile(project.target, project.noFloat);
    if (!profile.error.isEmpty()) rep.errors << QObject::tr("The target profile: %1").arg(profile.error);
    program.setWithout(mui_bundle_profile_without());
    auto readText = [&](const QString &relative, QByteArray *out) {
        if (relative.isEmpty()) return;
        QFile f(project.resolve(relative));
        if (f.open(QIODevice::ReadOnly)) *out = f.readAll();
        else rep.errors << QObject::tr("Could not read %1.").arg(relative);
    };
    QByteArray global, board;
    readText(project.globalScript, &global);
    readText(project.boardFile, &board);
    program.setGlobal(global);
    program.setBoard(board);
    for (const QString &screen : project.screens) {
        const QString &name = screen;
        const QString part = macroPart(screen);
        if (macros.contains(part)) {
            rep.errors << QObject::tr("The screens “%1” and “%2” would both be MUI_SCREEN_%3. Rename one of them.").arg(macros.value(part), screen, part);
            continue;
        }
        macros.insert(part, screen);
        QByteArray doc = project.screenXml(screen).toUtf8();
        XmlResult xml = XmlIO::parse(QString::fromUtf8(doc));
        if (!xml.ok()) {
            rep.errors << QObject::tr("%1, line %2: %3").arg(screen).arg(xml.errorLine).arg(xml.error);
            continue;
        }
        // A script of comments only, such as the one that Studio starts with, leaves the screen as it is without one.
        bool bare = false;
        for (qsizetype i = xml.root->children.size() - 1; i >= 0; --i) {
            const Node *s = xml.root->children[i];
            if (s->tag == QLatin1String("script") && s->attr(QStringLiteral("type")) == QLatin1String("muis") && !ScriptStarter::hasCode(s->text)) {
                delete xml.root->children.takeAt(i);
                bare = true;
            }
        }
        if (bare) doc = XmlIO::write(xml.root.get(), xml.device).toUtf8();
        const QStringList links = Schema::linkProblems(xml.root.get(), screen);
        if (!links.isEmpty()) { rep.errors << links; continue; }
        const auto scripts = typedScriptsOf(xml.root.get());
        const QString old = tinyScriptProblem(xml.root.get(), screen);
        if (!old.isEmpty()) { rep.errors << old; continue; }
        QString why;
        const int number = program.addScreen(name, scripts, doc, &why);
        if (number < 0) {
            rep.errors << why;
            continue;
        }
        // The bundle holds the compiled screen only: the runtime would prefer it to XML of the same name anyway.
        uint8_t *compiled = nullptr;
        uint32_t compiledSize = 0;
        char error[96];
        if (!mui_bundle_compile_screen(doc.constData(), size_t(doc.size()), &compiled, &compiledSize, error)) {
            rep.errors << QObject::tr("Could not compile %1: %2").arg(screen, QString::fromUtf8(error));
            continue;
        }
        items << Item{ name.toUtf8(), QByteArray(reinterpret_cast<const char *>(compiled), qsizetype(compiledSize)),
                       MUI_BUNDLE_SCREEN, MUI_SECTION_SCREENS, number };
        free(compiled);
    }
    // A template is a screen of its own kind: the runtime adds copies of its one element.
    for (const QString &key : project.templates) {
        const QString name = Project::templateName(key);
        const QByteArray doc = project.screenXml(key).toUtf8();
        const XmlResult xml = XmlIO::parse(QString::fromUtf8(doc));
        if (!xml.ok()) {
            rep.errors << QObject::tr("The template %1, line %2: %3").arg(name).arg(xml.errorLine).arg(xml.error);
            continue;
        }
        const QString old = tinyScriptProblem(xml.root.get(), name);
        if (!old.isEmpty()) { rep.errors << old; continue; }
        QString why;
        if (!program.addTemplate(name, typedScriptsOf(xml.root.get()), doc, &why)) {
            rep.errors << why;
            continue;
        }
        // The runtime takes no script in a copy. The functions are in the script image already.
        for (qsizetype i = xml.root->children.size() - 1; i >= 0; --i)
            if (xml.root->children[i]->tag == QLatin1String("script")) delete xml.root->children.takeAt(i);
        const QByteArray bare = XmlIO::write(xml.root.get(), xml.device).toUtf8();
        uint8_t *compiled = nullptr;
        uint32_t compiledSize = 0;
        char error[96];
        if (!mui_bundle_compile_screen(bare.constData(), size_t(bare.size()), &compiled, &compiledSize, error)) {
            rep.errors << QObject::tr("Could not compile the template %1: %2").arg(name, QString::fromUtf8(error));
            continue;
        }
        items << Item{ name.toUtf8(), QByteArray(reinterpret_cast<const char *>(compiled), qsizetype(compiledSize)),
                       MUI_BUNDLE_TEMPLATE, MUI_SECTION_SCREENS };
        free(compiled);
    }
    QTemporaryDir obj;
    for (const Resource &r : project.resources) {
        const bool font = r.kind == Resource::Kind::Font;
        const bool raw = r.kind == Resource::Kind::Data;
        const int section = raw ? MUI_SECTION_DATA : font ? MUI_SECTION_FONTS : MUI_SECTION_IMAGES;
        QByteArray data;
        QString why;
        if (raw) {
            QFile f(project.resolve(r.source));
            if (!f.open(QIODevice::ReadOnly)) {
                rep.errors << QObject::tr("Could not read %1.").arg(r.source);
                continue;
            }
            data = f.readAll();
        } else if (!bake(project, r, obj.path(), &data, &why)) {
            rep.errors << QObject::tr("Baking “%1” failed: %2").arg(r.name, why);
            continue;
        }
        items << Item{ r.name.toUtf8(), data, raw ? MUI_BUNDLE_DATA : font ? MUI_BUNDLE_FONT : MUI_BUNDLE_IMAGE, section };
        if (const MemoryRegion *m = project.memory(r.memory)) align[section] = qMax(align[section], powerOfTwo(m->align));
    }
    QByteArray code;
    if (!program.isEmpty() && rep.errors.isEmpty()) {
        compile(program, rep, &code);
        // The entry "main" holds what every screen shares, and "@<number>" the code of one screen, so that each is an asset.
        const uint8_t *image = reinterpret_cast<const uint8_t *>(code.constData());
        for (unsigned screen = 0; screen <= 255 && !code.isEmpty(); ++screen) {
            const uint8_t *part = nullptr;
            uint32_t size = 0;
            if (!mui_sc_part(image, size_t(code.size()), screen, &part, &size)) {
                if (!screen) rep.errors << QObject::tr("Could not split the compiled scripts.");
                continue;
            }
            items << Item{ screen ? QByteArray("@") + QByteArray::number(screen) : QByteArray("main"),
                           QByteArray(reinterpret_cast<const char *>(part), qsizetype(size)), MUI_BUNDLE_SCRIPT, MUI_SECTION_SCRIPTS };
        }
    }
    // The C that joins the firmware to the board declarations.
    QByteArray apiHeader, apiSource;
    if (!board.isEmpty() && rep.errors.isEmpty()) {
        const mui_sc_source_t unit{ "board", board.constData(), size_t(board.size()), 1, 0, nullptr };
        mui_sc_board_api_t api{};
        if (mui_sc_board_api(&unit, &api)) {
            apiHeader = api.header;
            apiSource = api.source;
        } else {
            for (size_t i = 0; i < api.result.diag_count; ++i)
                rep.errors << QObject::tr("board declarations, line %1: %2").arg(api.result.diags[i].line).arg(QString::fromUtf8(api.result.diags[i].message));
        }
        mui_sc_board_api_free(&api);
    }
    if (!rep.errors.isEmpty()) return rep;

    // 2. Lay them out.
    QList<mui_bundle_item_t> raw;
    for (const Item &i : items)
        raw << mui_bundle_item_t{ i.name.constData(), uint8_t(i.kind), uint8_t(i.section), i.data.constData(), uint32_t(i.data.size()), uint8_t(i.screen) };
    mui_bundle_image_t image;
    if (!mui_bundle_write(raw.constData(), size_t(raw.size()), align.data(), &image)) {
        rep.errors << QObject::tr("Could not make the bundle: %1").arg(QString::fromUtf8(image.error));
        mui_bundle_free(&image);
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
        for (int i = 0; i < MUI_BUNDLE_SECTIONS; ++i)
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
        mui_bundle_free(&image);
        return rep;
    }

    // 4. Write the files.
    const QDir out(rep.outputDir);
    auto write = [&](const QString &file, const QByteArray &bytes) {
        const bool code = file.endsWith(QLatin1String(".c")) || file.endsWith(QLatin1String(".h"));
        const QByteArray data = code ? withLicense(QString::fromUtf8(bytes)).toUtf8() : bytes;
        QDir().mkpath(QFileInfo(out.filePath(file)).path());
        QSaveFile f(out.filePath(file));
        if (f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit()) rep.files << file;
        else rep.errors << QObject::tr("Could not write %1.").arg(out.filePath(file));
    };
    // A section that was split off before must not stay when it is no longer part of the bundle.
    for (const char *stale : { "ui", "ui_table", "ui_screens", "ui_scripts", "ui_fonts", "ui_images", "ui_data" })
        QFile::remove(out.filePath(QStringLiteral("bin/%1.bin").arg(QLatin1String(stale))));

    const QString from = QStringLiteral("/* Generated by mUI Studio from %1. Do not edit. */\n").arg(QFileInfo(project.path()).fileName());
    QString names;
    for (const QString &screen : project.screens) {
        const QString &name = screen;
        names += QStringLiteral("#define MUI_SCREEN_%1 \"%2\"\n").arg(macroPart(name), name);
    }

    QString bin = from + QStringLiteral("#ifndef MUI_UI_BUNDLE_H\n#define MUI_UI_BUNDLE_H\n\n#include \"mui/mui_bundle.h\"\n\n") + names + QLatin1Char('\n');
    bool external = false;
    for (int i = 0; i < rep.blocks.size(); ++i) {
        const BundleBlock &b = rep.blocks[i];
        write(b.file, QByteArray(reinterpret_cast<const char *>(blockData[i]), qsizetype(b.size)));
        const QString N = b.name.toUpper();
        if (!b.memory.isEmpty()) {
            const MemoryRegion *m = project.memory(b.memory);
            external = external || m->kind == MemoryRegion::Kind::External;
            bin += QStringLiteral("/* Program %1 at this address, in %2. */\n#define MUI_%3_ADDR %4\n")
                       .arg(QFileInfo(b.file).fileName(), b.memory, N, hex32(b.address));
        }
        bin += QStringLiteral("#define MUI_%1_SIZE %2u\n").arg(N).arg(b.size);
        if (!b.memory.isEmpty() && !set.split)
            bin += QStringLiteral("\n/* mui_asset_t file = MUI_UI_FILE; then mui_bundle_open(&ui, &file). */\n#define MUI_UI_FILE %1\n")
                       .arg(assetAt(project, b.memory, b.address));
    }
    if (set.split) {
        bin += QStringLiteral("\n/* For mui_rt_set_bundle(). It is defined in ui_bundle.c. */\nextern const mui_bundle_t mui_ui;\n");
        QString c = from + QStringLiteral("#include \"ui_bundle.h\"\n\nconst mui_bundle_t mui_ui = {\n");
        QString sections;
        for (int i = 0; i < MUI_BUNDLE_SECTIONS; ++i) {
            QString at = QStringLiteral("MUI_ASSET_EXT(0)");        // empty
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
    if (external && !QFileInfo::exists(out.filePath(QStringLiteral("bin/ui_storage.c"))))
        write(QStringLiteral("bin/ui_storage.c"), tpl("ui_storage.c").toUtf8());

    const QString header = from + QStringLiteral("#ifndef UI_BUNDLE_DATA_H\n#define UI_BUNDLE_DATA_H\n\n#include \"mui/mui_bundle.h\"\n\n") + names +
                           QStringLiteral("\n/* For mui_rt_set_bundle(). */\nextern const mui_bundle_t mui_ui;\n\n#endif\n");
    write(QStringLiteral("c/ui_bundle_data.h"), header.toUtf8());
    QByteArray c = (QLatin1String(kDataLicenseNote) + from + QStringLiteral("/* To place an array, define its MUI_..._SECTION macro when you compile this file. */\n"
                                          "#include \"ui_bundle_data.h\"\n\n")).toUtf8();
    c += cArray(QStringLiteral("table"), image.table, image.table_size);
    QString sections;
    for (int i = 0; i < MUI_BUNDLE_SECTIONS; ++i) {
        if (image.section_size[i]) c += cArray(QString::fromLatin1(kSection[i]), image.section[i], image.section_size[i]);
        sections += image.section_size[i] ? QStringLiteral("        MUI_ASSET_MEM(mui_%1.bytes),\n").arg(kSection[i])
                                          : QStringLiteral("        MUI_ASSET_EXT(0),\n");
    }
    c += QStringLiteral("const mui_bundle_t mui_ui = {\n    MUI_ASSET_MEM(mui_table.bytes),\n    {\n%1    },\n};\n").arg(sections).toUtf8();
    write(QStringLiteral("c/ui_bundle_data.c"), c);
    for (const char *old : { "board_api.h", "board_api.c" }) QFile::remove(out.filePath(QLatin1String(old)));
    if (!apiSource.isEmpty()) {
        write(QStringLiteral("board_api.h"), apiHeader);
        write(QStringLiteral("board_api.c"), apiSource);
    }
    // The configuration of a firmware for this bundle.
    mui_bundle_uses_t uses{};
    char why[96];
    if (!mui_bundle_uses(&uses, image.file, image.file_size, 0, why)) rep.errors << QObject::tr("Could not read the bundle back: %1").arg(QString::fromUtf8(why));
    mui_bundle_free(&image);
    if (rep.errors.isEmpty()) {
        const QByteArray conf = Targets::confHeader(project.target, project.noFloat, uses);
        QSaveFile f(out.filePath(QStringLiteral("mui_conf.h")));
        if (!conf.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(conf) == conf.size() && f.commit()) rep.files << QStringLiteral("mui_conf.h");
        else rep.errors << QObject::tr("Could not write %1.").arg(out.filePath(QStringLiteral("mui_conf.h")));
    }
    if (rep.errors.isEmpty()) {
        rep.needs = RuntimeNeedsOf::scan(project, code).describe() + Pool::estimate(project).describe(project.target, 16, true) + Targets::describe(project);
        if (uses.script_memory)
            rep.needs << QObject::tr("The scripts need %1 bytes: give them as mui_rt_app_t.script, or give mui_config_t an allocator.").arg(uses.script_memory);
    }
    rep.ok = rep.errors.isEmpty();
    return rep;
}

}  // namespace BundleBuilder
