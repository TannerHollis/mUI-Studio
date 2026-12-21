// SPDX-License-Identifier: GPL-3.0-only
// Tests for the project file and the resource exporter.
#include <QtTest>

#include "core/BundleBuilder.h"
#include "core/EventTester.h"
#include "core/Exporter.h"
#include "core/RuntimeNeeds.h"
#include "core/ScriptStarter.h"
#include "core/PoolEstimate.h"
#include "core/TargetProfile.h"
#include "mui/mui_bundle.h"
#include "mui/mui_rt_target.h"
#include "core/Project.h"
#include "core/StaticExporter.h"
#include "core/Document.h"
#include "core/XmlIO.h"
#include "render/Renderer.h"

namespace {
const QString kRoot = QStringLiteral(MUI_ROOT_DIR);

void fill(Project &p, const QTemporaryDir &dir)
{
    p.create(dir.filePath("demo.muiproj"), "demo");
    p.display = { 320, 240, "rgb565", false };
    p.memories = {
        { "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 64 * 1024, 16 },
        { "qspi", MemoryRegion::Kind::External, 0x90000000u, 8 * 1024 * 1024, 4096 },
    };
    Resource logo;
    logo.name = "logo";
    logo.source = kRoot + "/resources/test_image.png";
    logo.memory = "qspi";
    Resource photo = logo;
    photo.name = "photo";
    photo.imageType = "a8";
    Resource ui;
    ui.name = "ui_font";
    ui.kind = Resource::Kind::Font;
    ui.source = kRoot + "/resources/fonts/Ubuntu-Regular.ttf";
    ui.memory = "flash";
    ui.fontSize = 12;
    ui.bpp = 4;
    p.resources = { logo, photo, ui };

}
}  // namespace

class ProjectTest : public QObject {
    Q_OBJECT
private slots:
    // A project in a folder with a space in its name: the baker reads its manifest, so the paths in it need quotes.
    void exportWorksInAFolderWithASpace()
    {
        QTemporaryDir dir;
        Project seed;
        fill(seed, dir);
        const QString sub = dir.filePath("My Project");
        QVERIFY(QDir().mkpath(sub));
        Project p;
        p.create(sub + "/demo.muiproj", "demo");
        p.display = seed.display;
        p.memories = seed.memories;
        p.resources = seed.resources;
        const ExportReport rep = Exporter::run(p);
        QVERIFY2(rep.ok, qPrintable(rep.errors.join("\n")));
        QVERIFY(QFileInfo(sub + "/build/qspi.bin").size() > 0);
        QVERIFY(QFileInfo(sub + "/build/flash.bin").size() > 0);
    }

    // A name that you type by hand in a .muiproj must be a C identifier, because the baker uses it as MUI_ASSET_<NAME>_ADDR.
    // The project says so, and the export stops before it runs the baker.
    void aHandTypedNameThatIsNotAnIdentifierIsReported()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("bad.muiproj"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<muiproj name=\"Bad\" output=\"build\">\n"
                "  <display width=\"320\" height=\"240\" format=\"rgb565\"/>\n"
                "  <memory name=\"qspi\" kind=\"external\" base=\"0x90000000\" size=\"1048576\" align=\"16\"/>\n"
                "  <resource name=\"my-font\" kind=\"font\" src=\"font.ttf\" memory=\"qspi\" size=\"12\" bpp=\"4\"/>\n"
                "  <resource name=\"logo.2\" kind=\"image\" src=\"x.png\" memory=\"qspi\" type=\"native\"/>\n"
                "</muiproj>\n");
        f.close();
        Project p;
        QString err;
        QVERIFY2(p.load(dir.filePath("bad.muiproj"), &err), qPrintable(err));
        const QString all = p.validate().join("\n");
        QVERIFY2(all.contains("my-font") && all.contains("C identifier"), qPrintable(all));
        QVERIFY2(all.contains("logo.2"), qPrintable(all));
        const ExportReport rep = Exporter::run(p);
        QVERIFY(!rep.ok);
        QVERIFY2(rep.errors.join("\n").contains("my-font"), qPrintable(rep.errors.join("\n")));
        QVERIFY(rep.log.isEmpty() || !rep.log.join("\n").contains("Baked"));
    }

    // A screen file can be called "main-menu" or "my screen". The runtime-document header turns the name into a macro,
    // so the name can't reach it as it is, and two names that become the same macro are an error.
    static void writeScreens(const QTemporaryDir &dir, const QStringList &names)
    {
        for (const QString &n : names) {
            QFile f(dir.filePath(n));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<?mui-studio width=\"320\" height=\"240\" format=\"argb8888\"?>\n<mui><label id=\"t\" x=\"4\" y=\"4\">Hi</label></mui>\n");
        }
    }

    // The C export names the symbols of a screen from its file name too: they are made safe, and a clash is reported.
    void theCExportMakesScreenNamesSafe()
    {
        QTemporaryDir dir;
        const QStringList names = { "main-menu.screen", "my screen.screen" };
        writeScreens(dir, names);
        Project p;
        p.create(dir.filePath("c.muiproj"), "c");
        p.display.width = 320; p.display.height = 240; p.display.format = "argb8888";
        p.screens = names;
        QVERIFY2(p.inlineScreenFiles(nullptr), "the screens of the test");
        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport rep = StaticExporter::run(p, options);
        QVERIFY2(rep.ok, qPrintable(rep.errors.join("\n")));
        QFile ui(dir.filePath("build/c/ui.c"));
        QVERIFY(ui.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(ui.readAll());
        QVERIFY(text.contains("main_menu") && text.contains("my_screen"));
        QVERIFY(text.contains("\"main-menu\"") || text.contains("\"my screen\""));     // ui_show() still takes the real name
        QVERIFY(!text.contains("ui_main-menu"));

        writeScreens(dir, { "other-one.screen", "other one.screen" });
        p.screens = { "other-one.screen", "other one.screen" };
        QVERIFY2(p.inlineScreenFiles(nullptr), "the screens of the test");
        const StaticExportReport clash = StaticExporter::run(p, options);
        QVERIFY(!clash.ok);
        QVERIFY2(clash.errors.join("\n").contains("Two screens"), qPrintable(clash.errors.join("\n")));
    }

    // A project for firmware without float: a script that uses it fails in the export, the bundle, and the event test.
    void aProjectWithoutFloatRefusesAScriptThatUsesIt()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("f.muiproj"), "f");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        QFile f(dir.filePath("a.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><label id=\"x\"/><script type=\"muis\">float half(int n) { return n / 2.0; }\nvoid go() { x->text = \"a\"; }</script></mui>");
        f.close();
        QVERIFY(p.inlineScreenFiles(nullptr));
        StaticExportOptions options;
        options.exportAssets = false;
        QVERIFY2(StaticExporter::run(p, options).errors.isEmpty(), "float is allowed by default");
        QVERIFY(BundleBuilder::run(p).errors.isEmpty());

        p.edit("no float", [](Project &q) { q.noFloat = true; });
        QVERIFY(p.noFloat);
        QVERIFY2(StaticExporter::run(p, options).errors.join('\n').contains("float"), "the C export");
        QVERIFY2(BundleBuilder::run(p).errors.join('\n').contains("float"), "the bundle");
        EventTester t;
        QString error;
        QVERIFY(!t.load(p, "a", &error));
        QVERIFY2(error.contains("float"), qPrintable(error));

        // The setting is in the project file, comes back, and undoes.
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));
        Project again;
        QVERIFY2(again.load(p.path(), &err), qPrintable(err));
        QVERIFY(again.noFloat);
        p.undo()->undo();
        QVERIFY(!p.noFloat);
    }

    // The build report says what the firmware must register and define.
    void theReportListsWhatTheFirmwareNeeds()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("n.muiproj"), "n");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        QFile f(dir.filePath("a.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><label id=\"x\" bg=\"#222\"/><slider/><script type=\"muis\">void go() { x.animate(\"x\", 100, 300, \"inout\"); }</script></mui>");
        f.close();
        QVERIFY(p.inlineScreenFiles(nullptr));
        RuntimeNeeds n = RuntimeNeedsOf::scan(p);
        QCOMPARE(n.tags, (QStringList{ "mui", "label", "slider" }));
        QVERIFY(n.features.contains("MUI_RT_SCRIPTS") && n.features.contains("MUI_RT_STYLE_ATTRS") && n.features.contains("MUI_CFG_ANIM"));
        QVERIFY(!n.features.contains("MUI_RT_CLASSES"));
        QVERIFY(!n.usesFloat);
        QVERIFY(n.limits.isEmpty());
        QVERIFY(n.describe().join('\n').contains("&mui_rt_tag_slider"));
        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport sr = StaticExporter::run(p, options);
        QVERIFY2(sr.needs.join('\n').contains("MUI_SC_FLOAT=0"), qPrintable(sr.errors.join('\n')));
        // The bundle knows the compiled screens and the script image, so it names what they record.
        const QString bundled = BundleBuilder::run(p).needs.join('\n');
        QVERIFY2(bundled.contains("mui_rt_tag_label") && bundled.contains("MUI_USE_SLIDER") && bundled.contains("MUI_RT_IDS") &&
                 bundled.contains("MUI_CFG_ANIM") && bundled.contains("about"), qPrintable(bundled));
    }

    void theReportNamesTheLimitsAProjectExceeds()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("l.muiproj"), "l");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        QString items;
        for (int i = 0; i < 40; ++i) items += (i ? "|" : "") + QString::number(i);
        QFile f(dir.filePath("a.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><listbox items=\"" + items.toUtf8() + "\"/></mui>");
        f.close();
        QVERIFY(p.inlineScreenFiles(nullptr));
        const RuntimeNeeds n = RuntimeNeedsOf::scan(p);
        QCOMPARE(n.limits.size(), 1);
        QVERIFY2(n.limits.first().contains("MUI_RT_ITEMS_MAX at least 40"), qPrintable(n.limits.first()));
    }

    // The target profile: what is off is saved, what depends on it goes off too, and a full profile is not in the file.
    void theTargetProfileIsSavedAndItsDependenciesFollow()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("t.muiproj"), "t");
        QVERIFY(p.target.isFull());
        QVERIFY(!Project::toXml(p).contains("<target"));
        // Turning a switch off turns off what needs it, and a widget's tags when its switch is off.
        p.target = Targets::withSwitch(p.target, "MUI_CFG_OBJ_STYLE", false);
        QVERIFY(!Targets::switchAllowed(p.target, "MUI_CFG_BORDER"));            // requires OBJ_STYLE
        QVERIFY(!Targets::switchAllowed(p.target, "MUI_RT_STYLE_ATTRS"));
        QVERIFY(Targets::switchAllowed(p.target, "MUI_CFG_ANIM"));
        QVERIFY(Targets::whySwitchOff(p.target, "MUI_CFG_BORDER").contains("MUI_CFG_OBJ_STYLE"));
        p.target = Targets::withSwitch(p.target, "MUI_CFG_OBJ_STYLE", true);
        QVERIFY(p.target.isFull());
        p.target = Targets::withTag(p.target, "listbox", false);
        QVERIFY(!Targets::tagAllowed(p.target, "combobox"));                     // a combobox needs a listbox
        QVERIFY(Targets::tagAllowed(p.target, "label"));
        p.target = Targets::withTag(p.target, "combobox", true);                 // turning it on brings the listbox back
        QVERIFY(Targets::tagAllowed(p.target, "listbox"));
        p.target = Targets::withTag(p.target, "tab", false);
        QVERIFY(!Targets::tagAllowed(p.target, "tabview"));                      // the pair goes together
        p.target = Targets::withTag(p.target, "panel", false);
        QVERIFY(!Targets::switchAllowed(p.target, "MUI_CFG_PANEL_NONE"));        // needs MUI_USE_PANEL
        p.target.limits.insert("screens", 6);
        QVERIFY(Targets::savedFlash(p.target, false) > 0);
        // It is in the file and comes back.
        p.noFloat = true;
        const QString xml = Project::toXml(p);
        QVERIFY(xml.contains("<off tag=\"tab\"/>") && xml.contains("<limit name=\"screens\" value=\"6\"/>") && xml.contains("float=\"false\""));
        QString error;
        QVERIFY(p.save(&error));
        Project q;
        QVERIFY2(q.load(dir.filePath("t.muiproj"), &error), qPrintable(error));
        QVERIFY(q.target == p.target);
        QVERIFY(q.noFloat);
        QVERIFY(!Targets::switchAllowed(q.target, "MUI_SC_FLOAT", q.noFloat));
        // The presets are real profiles: Full is nothing off, and Minimal turns off more than Standard.
        QVERIFY(Targets::preset("full").isFull());
        QVERIFY(Targets::savedFlash(Targets::preset("minimal"), false) > Targets::savedFlash(Targets::preset("standard"), false));
        // Studio's presets are the runtime's: the same switches off, the same sizes.
        unsigned count = 0;
        const mui_rt_target_preset_t *rt = mui_rt_target_presets(&count);
        QCOMPARE(unsigned(Targets::presets().size()), count);
        for (unsigned i = 0; i < count; ++i) {
            const QString name = QString::fromLatin1(rt[i].name).toLower();
            const Targets::Preset s = Targets::presets().at(int(i));
            QCOMPARE(s.name, name);
            QCOMPARE(s.flash, quint32(rt[i].flash));
            QCOMPARE(s.ram, quint32(rt[i].ram));
            const TargetProfile profile = Targets::preset(name);
            // Every switch of the runtime's list is off, and all the tags of a switch that is a widget's.
            for (const QString &macro : QString::fromLatin1(rt[i].off).split(' ', Qt::SkipEmptyParts))
                QVERIFY2(profile.offSwitches.contains(macro) || macro.startsWith("MUI_USE_"), qPrintable(name + " " + macro));
        }
        QCOMPARE(Targets::presets().size(), 3);
        QVERIFY(!Targets::preset("minimal").offTags.isEmpty() && !Targets::presets().first().engine);
        // Undo and Redo of a project edit keep the profile.
        p.edit("Target", [](Project &x) { x.target = Targets::preset("minimal"); });
        QCOMPARE(p.target.preset, QString("minimal"));
        p.undo()->undo();
        QVERIFY(p.target.preset != QLatin1String("minimal"));
    }

    // "Match my firmware" reads a config header, compiler options, or a report, and only what is set to 0 is off.
    void aFirmwareConfigGivesTheMatchingProfile()
    {
        const QString header =
            "/* The firmware of the thermostat */\n"
            "#define MUI_USE_LABEL 1\n#define MUI_USE_CHART 0\n#define MUI_USE_LISTBOX 0\n"
            "#define MUI_CFG_SHADOW 0   // saves flash\n#define MUI_CFG_ANIM 1\n#define MUI_SC_FLOAT 0\n#define MUI_CFG_FUTURE_THING 0\n";
        const Targets::Imported h = Targets::fromFirmware(header);
        QVERIFY(h.profile.offTags.contains("chart") && h.profile.offTags.contains("listbox"));
        QVERIFY(!h.profile.offTags.contains("label"));
        QVERIFY(h.profile.offSwitches.contains("MUI_CFG_SHADOW") && !h.profile.offSwitches.contains("MUI_CFG_ANIM"));
        QVERIFY(h.noFloat && !h.profile.offSwitches.contains("MUI_SC_FLOAT"));
        QVERIFY(!Targets::tagAllowed(h.profile, "combobox"));                         // needs the list box
        QVERIFY(h.found >= 6);
        QVERIFY(h.unknown.contains("MUI_CFG_FUTURE_THING"));
        // Compiler options and a report with equals signs read the same.
        const Targets::Imported o = Targets::fromFirmware("-DMUI_USE_ARC=0 -DMUI_SC_STRINGS=0 -DMUI_CFG_KINETIC=1");
        QVERIFY(o.profile.offTags.contains("arc") && o.profile.offSwitches.contains("MUI_SC_STRINGS") && !o.profile.offSwitches.contains("MUI_CFG_KINETIC"));
        const Targets::Imported r = Targets::fromFirmware("MUI_CFG_BORDER = 0\nMUI_RT_TIMERS=0\n");
        QVERIFY(r.profile.offSwitches.contains("MUI_CFG_BORDER") && r.profile.offSwitches.contains("MUI_RT_TIMERS"));
        // A file that sets nothing of the runtime's finds nothing.
        QCOMPARE(Targets::fromFirmware("int main(void) { return 0; }").found, 0);
    }

    // A project that uses what its target turned off gets a list of where. Nothing is changed.
    void aProjectListsWhatItUsesThatTheTargetLeavesOut()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("v.muiproj"), "v");
        p.screens = QStringList{ "a" };
        p.screenText.clear();
        p.screenText.insert("a", "<mui><label text=\"x\"/><chart/><panel shadow=\"4\"/></mui>");
        QVERIFY(Targets::violations(p).isEmpty());                                 // Full allows all of it
        p.target = Targets::withTag(p.target, "chart", false);
        p.target = Targets::withSwitch(p.target, "MUI_CFG_SHADOW", false);
        const QList<Targets::Violation> v = Targets::violations(p);
        QStringList what;
        for (const Targets::Violation &x : v) { QCOMPARE(x.screen, QString("a")); what << x.what; }
        QVERIFY2(what.contains("chart") && what.contains("MUI_CFG_SHADOW"), qPrintable(what.join(',')));
        QVERIFY(!what.contains("label"));
        QCOMPARE(p.screenText.value("a"), QString("<mui><label text=\"x\"/><chart/><panel shadow=\"4\"/></mui>"));
    }

    // What one draw of an image takes from the pool, by the rules of src/mui_image.c.
    void theImageWorkBufferFollowsTheCoreRules()
    {
        QCOMPARE(PoolEstimate::imageNeed(100, "native", false, false, 16, 1), 0);       // a plain image from memory
        QCOMPARE(PoolEstimate::imageNeed(100, "native", true, false, 16, 1), 200);      // the decoded row of a compressed image
        QCOMPARE(PoolEstimate::imageNeed(10, "p4", false, true, 16, 1), 64);            // the palette copy: 16 colors of 4 bytes, even when plain
        QCOMPARE(PoolEstimate::imageNeed(10, "p4", false, false, 16, 1), 0);            // not from external storage
        QCOMPARE(PoolEstimate::imageNeed(10, "argb", true, false, 16, 2), 40 + 96);     // decoded row, and (10 + 2) x 2 pixels of 4 bytes
        QCOMPARE(PoolEstimate::imageNeed(10, "native-alpha", true, false, 16, 1), 32);  // the stride and a byte for each pixel, rounded to 8
    }

    // The screen compiler takes Studio's profile, so that Studio and the mui_screen tool apply one rule.
    void theCompilerChecksTheProfileOfTheTarget()
    {
        const QByteArray ok = "<mui><button text=\"B\"/></mui>", tabs = "<mui><tabview><tab/><tab/><tab/></tabview></mui>";
        const auto compile = [](const QByteArray &xml) {
            uint8_t *out = nullptr;
            uint32_t size = 0;
            char error[96] = {};
            const bool good = mui_bundle_compile_screen(xml.constData(), size_t(xml.size()), &out, &size, error);
            free(out);
            return good ? QString() : QString::fromUtf8(error);
        };
        {
            TargetProfile t = Targets::preset("minimal");
            Targets::CompilerProfile scope(t, false);
            QVERIFY2(scope.error.isEmpty(), qPrintable(scope.error));
            QVERIFY(compile(ok).isEmpty());
            QVERIFY2(compile(tabs).contains("MUI_USE_TABVIEW"), qPrintable(compile(tabs)));
        }
        QVERIFY(compile(tabs).isEmpty());                       // the profile ends with its scope
        {
            TargetProfile t;
            t.limits.insert("MUI_CFG_TABS_MAX", 2);
            Targets::CompilerProfile scope(t, false);
            QVERIFY2(compile(tabs).contains("MUI_CFG_TABS_MAX"), qPrintable(compile(tabs)));
        }
    }

    // The memory modes of an older Studio open as the closest profile, and the new choice is saved and read back.
    void anOldMemoryModeOpensAsTheClosestProfile()
    {
        QCOMPARE(Targets::profileOfLegacyMemory("static"), QString("constrained"));
        QCOMPARE(Targets::profileOfLegacyMemory("pool"), QString("standard"));
        QCOMPARE(Targets::profileOfLegacyMemory("heap"), QString("dynamic"));
        QTemporaryDir dir;
        QFile f(dir.filePath("old.muiproj"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<muiproj name=\"Old\" output=\"build\">\n  <display width=\"320\" height=\"240\" format=\"rgb565\"/>\n  <target memory=\"heap\" memory-size=\"9000\" image-work=\"640\"/>\n</muiproj>\n");
        f.close();
        Project p;
        QString error;
        QVERIFY2(p.load(dir.filePath("old.muiproj"), &error), qPrintable(error));
        QCOMPARE(p.target.memProfile, QString("dynamic"));
        QCOMPARE(p.target.legacyMemory, QString("heap"));
        QCOMPARE(p.target.memSize.value("screen"), 9000);
        QCOMPARE(p.target.memSize.value("image"), 640);
        p.target.legacyMemory.clear();
        p.target.memMode.insert("display", "alloc");
        QVERIFY2(p.save(&error), qPrintable(error));
        Project q;
        QVERIFY2(q.load(p.path(), &error), qPrintable(error));
        QCOMPARE(q.target.memProfile, QString("dynamic"));
        QCOMPARE(q.target.memMode.value("display"), QString("alloc"));
        QCOMPARE(q.target.memSize.value("screen"), 9000);
        QVERIFY(q.target.legacyMemory.isEmpty());
    }

    // The pool follows the runtime's formula: its worked example is 280 bytes, and the largest screen counts.
    void thePoolOfAScreenFollowsTheRuntimesFormula()
    {
        QCOMPARE(Pool::block(0), 4);
        QCOMPARE(Pool::block(1), 8);
        QCOMPARE(Pool::block(24), 28);
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("pool.muiproj"), "pool");
        p.display.width = 128;
        p.display.height = 64;
        p.display.format = "rgb565";
        p.screens = QStringList{ "small", "big" };
        p.screenText.clear();
        // The example of the runtime's documents: label id "t" with "Hi", and a button "B" with onclick "f".
        p.screenText.insert("small", "<mui><label id=\"t\" text=\"Hi\"/><button text=\"B\" onclick=\"f\"/></mui>");
        p.screenText.insert("big", "<mui><label text=\"Hi\"/><button text=\"B\" onclick=\"f\"/><slider/><listbox items=\"One|Two\"/></mui>");
        const PoolEstimate e = Pool::estimate(p);
        QCOMPARE(e.pages.size(), 2);
        QCOMPARE(e.pages.at(0).bytes, 280);
        QCOMPARE(e.pages.at(0).elements, 2);
        QCOMPARE(e.largestPage, QString("big"));                       // the largest page, not the sum
        QCOMPARE(e.largestBytes, e.pages.at(1).bytes);
        QVERIFY(e.largestBytes > 280);
        QCOMPARE(e.stride, 256);                                       // 128 pixels of 16 bits
        QCOMPARE(e.need("screen", false), (e.largestBytes + 216 + 7) & ~7);       // the largest screen, and the free list of a static block
        QCOMPARE(e.need("display", false), (e.stride * 16 * 2 + 4 + 7) & ~7);        // 16 lines of the display twice, with a header
        QCOMPARE(e.need("storage", false), e.external ? 512 : 0);
        // It is in the build report.
        QVERIFY2(StaticExporter::run(p, StaticExportOptions()).needs.join('\n').contains("Screen: allocated"), "report");
    }

    // The build refuses what the target left out, and says so with the screen. The C export writes the target into config.h.
    void theBuildsRefuseWhatTheTargetLeavesOut()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("b.muiproj"), "b");
        p.screens = QStringList{ "a" };
        p.resources.clear();
        p.screenText.clear();
        p.screenText.insert("a", "<mui><label text=\"x\"/><chart/></mui>");
        StaticExportOptions options;
        options.exportAssets = false;
        QVERIFY2(StaticExporter::run(p, options).errors.isEmpty(), "Full allows a chart");
        p.target = Targets::withTag(p.target, "chart", false);
        StaticExportReport r = StaticExporter::run(p, options);
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join(' ').contains("a uses <chart>"), qPrintable(r.errors.join(' ')));
        BundleReport b = BundleBuilder::run(p);
        QVERIFY(!b.ok);
        QVERIFY2(b.errors.join(' ').contains("a uses <chart>"), qPrintable(b.errors.join(' ')));
        // Inside the profile, the build works and the report and config.h say what the target is.
        p.screenText.insert("a", "<mui><label text=\"x\"/></mui>");
        p.target = Targets::withSwitch(p.target, "MUI_CFG_KINETIC", false);
        r = StaticExporter::run(p, options);
        QVERIFY2(r.ok, qPrintable(r.errors.join(' ')));
        QVERIFY(r.needs.join('\n').contains("The target of this project"));
        QFile config(QDir(r.outputDir).filePath("config.h"));
        QVERIFY(config.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(config.readAll());
        QVERIFY(text.contains("The target of the project") && text.contains("#define MUI_CFG_KINETIC 0"));
        // Where the memory of each feature comes from: the standard profile allocates the screen and the image rows, and the
        // display band, the storage buffer, and the script block are static blocks. The profile of the project changes it.
        const auto exported = [&](const char *name) {
            QFile f(QDir(StaticExporter::run(p, options).outputDir).filePath(name));
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        QCOMPARE(p.target.memProfile, QString("standard"));
        QVERIFY(exported("config.h").contains("#define MUI_RT_MEM_SCREEN 1") && exported("config.h").contains("#define MUI_RT_MEM_DISPLAY 0") && exported("config.h").contains("#define MUI_RT_MEM_DISPLAY_SIZE"));
        QVERIFY(exported("config.h").contains("#define MUI_CFG_STDLIB_ALLOC 1"));
        QVERIFY(exported("ui.c").contains("g_mem_display") && !exported("ui.c").contains("g_mem_screen") && exported("ui.c").contains("return UI_MALLOC(n)"));
        QVERIFY(StaticExporter::run(p, options).needs.join('\n').contains("Display band: static"));
        p.target.memProfile = "constrained";
        QVERIFY(exported("config.h").contains("#define MUI_RT_MEM_SCREEN 0") && exported("config.h").contains("#define MUI_CFG_STDLIB_ALLOC 0"));
        QVERIFY(exported("ui.c").contains("g_mem_screen") && !exported("ui.c").contains("malloc"));
        p.target.memProfile = "dynamic";
        QVERIFY(exported("config.h").contains("#define MUI_RT_MEM_DISPLAY 1") && !exported("ui.c").contains("g_arena"));
        QVERIFY2(StaticExporter::run(p, options).needs.join('\n').contains("allocated. There is nothing to size"), "report");
        p.target.memProfile = "standard";
        p.target.memMode.insert("screen", "static");
        p.target.memSize.insert("screen", 9000);
        QVERIFY(exported("config.h").contains("#define MUI_RT_MEM_SCREEN 0") && exported("config.h").contains("#define MUI_RT_MEM_SCREEN_SIZE 9000"));
        p.target.memMode.clear();
        p.target.memSize.clear();
        // A script feature that the target turned off fails the build at its line.
        p.screenText.insert("a", "<mui><label id=\"t\"/><script type=\"muis\">void tick() { }\nvoid on_open() {\n    after(100, tick);\n}</script></mui>");
        p.target = Targets::withSwitch(p.target, "MUI_RT_TIMERS", false);
        r = StaticExporter::run(p, options);
        QVERIFY2(!r.ok && r.errors.join(' ').contains("MUI_RT_TIMERS"), qPrintable(r.errors.join(' ')));
        b = BundleBuilder::run(p);
        QVERIFY2(!b.ok && b.errors.join(' ').contains("MUI_RT_TIMERS"), qPrintable(b.errors.join(' ')));
        p.target = Targets::withSwitch(p.target, "MUI_RT_TIMERS", true);
        QVERIFY2(StaticExporter::run(p, options).ok, "with the timers on it builds");
        p.screenText.insert("a", "<mui><label text=\"x\"/></mui>");
        // The runtime's limits: a table with the defaults, and the ones in a screen are checked when they are set.
        QVERIFY(Targets::limitRows().size() >= 20);
        bool tabsRow = false;
        for (const Targets::LimitRow &row : Targets::limitRows()) tabsRow = tabsRow || (row.key == "MUI_CFG_TABS_MAX" && row.defaultValue == 6 && row.enforced);
        QVERIFY(tabsRow);
        TargetProfile lowered;
        lowered.limits.insert("MUI_RT_TIMER_MAX", 2);        // 8 by default, 36 bytes each
        QCOMPARE(Targets::limitRamSaved(lowered), 6 * 36);
        QCOMPARE(Targets::limitRamSaved(TargetProfile()), 0);
        p.target.limits.insert("MUI_CFG_TABS_MAX", 2);
        p.target.limits.insert("MUI_RT_DEPTH_MAX", 2);
        p.target.limits.insert("MUI_SC_ID", 4);
        p.screenText.insert("a", "<mui><tabview><tab/><tab/><tab/></tabview><panel><panel><label id=\"longname\"/></panel></panel></mui>");
        const QList<Targets::Violation> lv = Targets::violations(p);
        QStringList lw;
        for (const Targets::Violation &x : lv) lw << x.what;
        QVERIFY2(lw.join('|').contains("tabs of a tab view") && lw.join('|').contains("nesting of <label>") && lw.join('|').contains("longname"), qPrintable(lw.join('|')));
        p.target.limits.remove("MUI_CFG_TABS_MAX");
        p.target.limits.remove("MUI_RT_DEPTH_MAX");
        p.target.limits.remove("MUI_SC_ID");
        p.screenText.insert("a", "<mui><label text=\"x\"/></mui>");
        // Limits: too many screens, or too many elements on one.
        p.target.limits.insert("screens", 1);
        p.screens << "b";
        p.screenText.insert("b", "<mui/>");
        QVERIFY(StaticExporter::run(p, options).errors.join(' ').contains("2 screens"));
        p.screens.removeLast();
        p.target.limits.remove("screens");
        p.target.limits.insert("elements", 1);
        p.screenText.insert("a", "<mui><label/><label/></mui>");
        QVERIFY(StaticExporter::run(p, options).errors.join(' ').contains("2 elements"));
    }

    // A script that Studio just started has comments only. It adds no script engine to the build.
    void aScriptOfCommentsOnlyAddsNothingToTheBuild()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("c.muiproj"), "c");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        QFile f(dir.filePath("a.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><label id=\"title\"/><script type=\"muis\"><![CDATA[" + ScriptStarter::screen().toUtf8() + "]]></script></mui>");
        f.close();
        QVERIFY(p.inlineScreenFiles(nullptr));
        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport r = StaticExporter::run(p, options);
        QVERIFY2(r.errors.isEmpty(), qPrintable(r.errors.join('\n')));
        QVERIFY2(!r.files.join('\n').contains("muis_scripts"), qPrintable(r.files.join('\n')));
        const BundleReport b = BundleBuilder::run(p);
        QVERIFY2(b.errors.isEmpty(), qPrintable(b.errors.join('\n')));
        QVERIFY(!b.needs.join('\n').contains("MUI_RT_HANDLERS"));
        // With code in it, the script counts.
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui><label id=\"title\"/><script type=\"muis\"><![CDATA[" + ScriptStarter::screen().toUtf8() + "void go() { title->text = \"x\"; }\n]]></script></mui>");
        f.close();
        p.screenText.clear();
        p.screens = QStringList{ "a.screen" };
        QVERIFY(p.inlineScreenFiles(nullptr));
        const StaticExportReport coded = StaticExporter::run(p, options);
        QVERIFY2(coded.files.join('\n').contains("muis_scripts"), qPrintable(coded.errors.join('\n') + '|' + coded.files.join(',')));
    }

    void theCExportRefusesWhatItCannotRun()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("t.muiproj"), "t");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        StaticExportOptions options;
        options.exportAssets = false;
        auto errors = [&](const QByteArray &xml) {
            QFile f(dir.filePath("a.screen"));
            if (!f.open(QIODevice::WriteOnly)) return QString("no file");
            f.write(xml);
            f.close();
            p.screens = QStringList{ "a.screen" };
            p.inlineScreenFiles(nullptr);
            return StaticExporter::run(p, options).errors.join('\n');
        };
        const QByteArray typed = "<script type=\"muis\">void two(int a, int b) { }</script>";
        QVERIFY(errors("<mui><button onclick=\"two\"/>" + typed + "</mui>").contains("nothing, or the element"));
        QVERIFY(errors("<mui>" + typed + "<script>print(1)</script></mui>").contains("TinyScript"));
        QVERIFY(errors("<mui><script type=\"muis\">void f() { gone(); }</script></mui>").contains("a, script"));
        QVERIFY(errors("<mui><panel id=\"list\"/><script type=\"muis\">void f() { template(\"Missing\"); }</script></mui>").contains("Missing"));
        QVERIFY(errors("<mui><tooltip for=\"b\"/><button id=\"b\"/></mui>").contains("element before it"));
        QVERIFY(errors("<mui><button id=\"b\"/><scrollbar for=\"b\"/></mui>").contains("scroll view before it"));
    }

    void theScreenStyleIsSavedDrawnAndExported()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("s.muiproj"), "s");
        p.screens = QStringList{ "a.screen" };
        p.resources.clear();
        QFile f(dir.filePath("a.screen"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui/>");
        f.close();
        QVERIFY2(p.inlineScreenFiles(nullptr), "the screens of the test");
        p.edit("style", [](Project &q) { q.display.style = "mui-light"; });
        QString error;
        QVERIFY2(p.save(&error), qPrintable(error));
        Project again;
        QVERIFY2(again.load(p.path(), &error), qPrintable(error));
        QCOMPARE(again.display.style, QString("mui-light"));

        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport r = StaticExporter::run(again, options);
        QVERIFY2(r.ok, qPrintable(r.errors.join("\n")));
        QFile ui(r.outputDir + "/ui.c");
        QVERIFY(ui.open(QIODevice::ReadOnly));
        QVERIFY(ui.readAll().contains("mui_style_mui_light();"));

        // The canvas draws the cream background, and the dark one again when the style goes back.
        Document doc;
        Renderer::instance().setProject(&again);
        const QRgb cream = Renderer::instance().render(doc).image.pixel(2, 2);
        QVERIFY2(qRed(cream) > 240 && qGreen(cream) > 230 && qBlue(cream) > 200 && qBlue(cream) < 240, qPrintable(QColor(cream).name()));
        again.display.style = "dark";
        const QRgb dark = Renderer::instance().render(doc).image.pixel(2, 2);
        Renderer::instance().setProject(nullptr);
        QVERIFY2(qRed(dark) < 80, qPrintable(QColor(dark).name()));
    }

    // The library was called mgui. A project and a screen from then still open, under the names of today, and
    // saving writes the new names.
    void filesFromBeforeTheRenameStillOpen()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("old.mguiproj"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mguiproj name=\"Old\" output=\"build\">\n"
                "  <display width=\"320\" height=\"240\" format=\"rgb565\"/>\n"
                "  <screen src=\"old.screen\"/>\n"
                "  <scripts global=\"global.mgs\"/>\n"
                "</mguiproj>\n");
        f.close();
        QFile s(dir.filePath("old.screen"));
        QVERIFY(s.open(QIODevice::WriteOnly));
        s.write("<mgui>\n  <label id=\"a\" text=\"Hello\" onclick=\"go\"/>\n"
                "  <script type=\"mgs\">void go() { count++; a->text = \"Hi\"; }</script>\n</mgui>\n");
        s.close();
        Project p;
        QString err;
        QVERIFY2(p.load(dir.filePath("old.mguiproj"), &err), qPrintable(err));
        QCOMPARE(p.name(), QString("Old"));
        QCOMPARE(p.globalScript, QString("global.mgs"));

        Document doc;
        QVERIFY2(XmlIO::load(doc, dir.filePath("old.screen"), &err), qPrintable(err));
        QCOMPARE(doc.root()->tag, QString("mui"));
        const QString text = XmlIO::write(doc.root(), doc.device());
        QVERIFY2(text.contains("<mui") && !text.contains("mgui"), qPrintable(text));
        QVERIFY2(text.contains("type=\"muis\"") && !text.contains("mgs"), qPrintable(text));

        // The scripts still compile, and the global one keeps its file name.
        QFile g(dir.filePath("global.mgs"));
        QVERIFY(g.open(QIODevice::WriteOnly));
        g.write("int count;\n");
        g.close();
        StaticExportOptions options;
        options.exportAssets = false;
        const StaticExportReport r = StaticExporter::run(p, options);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
    }

    // A file that comes into `assets` never writes over another, and one that no resource uses is named.
    void filesAreCopiedIntoTheAssetsFolder()
    {
        QTemporaryDir dir, outside;
        auto write = [](const QString &path, const QByteArray &data) {
            QDir().mkpath(QFileInfo(path).path());
            QFile f(path);
            return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
        };
        QVERIFY(write(outside.filePath("logo.png"), "one"));
        QVERIFY(write(outside.filePath("other/logo.png"), "two"));
        Project p;
        p.create(dir.filePath("p.muiproj"), "p");
        QVERIFY(p.assetFiles().isEmpty());
        QVERIFY(p.assetsWarning().isEmpty());
        QString err;
        QCOMPARE(p.importAsset(outside.filePath("logo.png"), &err), QString("assets/logo.png"));
        QCOMPARE(p.importAsset(outside.filePath("logo.png"), &err), QString("assets/logo.png"));     // the same file
        QCOMPARE(p.importAsset(outside.filePath("other/logo.png"), &err), QString("assets/logo_2.png"));
        QCOMPARE(p.importAsset("assets/logo.png", &err), QString("assets/logo.png"));                // it is there already
        QVERIFY(p.importAsset(outside.filePath("none.png"), &err).isEmpty() && !err.isEmpty());
        QVERIFY(write(dir.filePath("assets/sub/table.bin"), "x"));
        QVERIFY(write(dir.filePath("assets/Thumbs.db"), "x"));
        QCOMPARE(p.assetFiles(), QStringList({ "assets/logo.png", "assets/logo_2.png", "assets/sub/table.bin" }));
        Resource r;
        r.name = "logo";
        r.source = "assets/logo.png";
        p.resources = { r };
        QCOMPARE(p.unconfiguredAssets(), QStringList({ "assets/logo_2.png", "assets/sub/table.bin" }));
        QVERIFY(p.assetsWarning().contains("assets/sub/table.bin") && !p.assetsWarning().contains("assets/logo.png"));
    }

    void fileRoundTrip()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        p.screens << "main" << "settings";
        p.display.swapBytes = true;
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));

        Project q;
        QVERIFY2(q.load(p.path(), &err), qPrintable(err));
        QCOMPARE(Project::toXml(q), Project::toXml(p));
        QCOMPARE(q.memories.size(), 2);
        QCOMPARE(q.memories[1].base, 0x90000000u);
        QCOMPARE(q.screens, QStringList({ "main", "settings" }));
        QCOMPARE(q.display.bakerFormat(), QString("rgb565swap"));
    }

    void projectEditsUndoAndRedo()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));
        QVERIFY(!p.isModified());
        QSignalSpy changed(&p, &Project::changed);

        p.edit("Add screen", [](Project &q) { q.screens << "a"; });
        p.edit("Change project properties", [](Project &q) { q.display.width = 480; q.display.format = "argb8888"; q.setName("renamed"); });
        p.edit("Remove resource", [](Project &q) { q.resources.removeIf([](const Resource &r) { return r.name == "logo"; }); });
        QVERIFY(p.isModified());
        QCOMPARE(p.undo()->count(), 3);
        QCOMPARE(p.undo()->undoText(), QString("Remove resource"));
        QVERIFY(!p.resource("logo"));
        QVERIFY(changed.count() > 0);

        p.undo()->undo();
        QVERIFY(p.resource("logo"));
        QCOMPARE(p.display.width, 480);
        p.undo()->undo();
        QCOMPARE(p.display.width, 320);
        QCOMPARE(p.display.format, QString("rgb565"));
        QCOMPARE(p.name(), QString("demo"));
        QCOMPARE(p.screens, QStringList({ "a" }));
        p.undo()->undo();
        QVERIFY(p.screens.isEmpty());
        QVERIFY2(!p.isModified(), "undoing back to the saved project leaves it unmodified");

        p.undo()->redo();
        p.undo()->redo();
        p.undo()->redo();
        QCOMPARE(p.name(), QString("renamed"));
        QVERIFY(!p.resource("logo"));
        QVERIFY(p.isModified());

        // Saving makes the current state the clean one, and opening a project starts with no history.
        QVERIFY(p.save(&err));
        QVERIFY(!p.isModified());
        p.undo()->undo();
        QVERIFY(p.isModified());
        Project q;
        QVERIFY(q.load(p.path(), &err));
        QCOMPARE(q.undo()->count(), 0);
    }

    // A template is kept in the project file beside the screens, and undo works on it as on a screen.
    void templatesAreKeptInTheProjectFile()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("t.muiproj"), "t");
        p.screens = { "main" };
        p.screenText.insert("main", Project::blankScreen());
        const QString row = Project::templateKey("Row");
        p.edit("Add template", [&](Project &q) {
            q.templates << row;
            q.screenText.insert(row, Project::blankTemplate());
        });
        QVERIFY(p.templateNameProblem("Row").size());
        QVERIFY(p.templateNameProblem("2nd row").size());
        QVERIFY(p.templateNameProblem("Card").isEmpty());
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));

        Project q;
        QVERIFY2(q.load(p.path(), &err), qPrintable(err));
        QCOMPARE(q.templates, QStringList{ row });
        QCOMPARE(q.screens, QStringList{ "main" });
        QCOMPARE(q.screenText.value(row), p.screenText.value(row));
        QVERIFY(!q.isModified());

        q.renameScreen(row, Project::templateKey("Item"));
        QCOMPARE(q.templates, QStringList{ "#Item" });
        q.undo()->undo();
        QCOMPARE(q.templates, QStringList{ row });
        QCOMPARE(q.screenText.value(row), p.screenText.value(row));

        q.screenText.insert(row, "<mui><label>a</label><label>b</label></mui>");
        QVERIFY2(q.validate().join(' ').contains("exactly one top element"), qPrintable(q.validate().join(' ')));
    }

    void validationCatchesMistakes()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        QVERIFY2(p.validate().isEmpty(), qPrintable(p.validate().join('\n')));

        Project bad;
        fill(bad, dir);
        bad.resources[0].name = "2fast";
        bad.resources[1].memory = "nowhere";
        bad.resources[2].source = "missing.ttf";
        bad.memories[1].base = 0x08040000u;             // overlaps flash
        QVERIFY(bad.validate().size() >= 4);
    }

    void exportPlacesAssets()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        const ExportReport r = Exporter::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        QCOMPARE(r.assets.size(), 3);

        quint32 logoAddr = 0, photoAddr = 0, fontAddr = 0;
        for (const PlacedAsset &a : r.assets) {
            QVERIFY(a.size > 12);
            if (a.name == "logo") logoAddr = a.address;
            if (a.name == "photo") photoAddr = a.address;
            if (a.name == "ui_font") fontAddr = a.address;
        }
        QCOMPARE(logoAddr, 0x90000000u);                 // first in its memory
        QCOMPARE(photoAddr % 4096, 0u);                  // on a sector boundary
        QVERIFY(photoAddr > logoAddr);
        QCOMPARE(fontAddr, 0x08040000u);

        // The .bin files exist and are as big as the report says.
        for (const MemoryUse &m : r.memories) {
            QFileInfo fi(m.binPath);
            QVERIFY(fi.exists());
            QVERIFY(fi.size() > 0 && quint32(fi.size()) == m.used);
        }

        QFile h(r.headerPath);
        QVERIFY(h.open(QIODevice::ReadOnly));
        const QString header = QString::fromUtf8(h.readAll());
        QVERIFY(header.contains("#define MUI_ASSET_LOGO MUI_ASSET_EXT(0x90000000u)"));
        QVERIFY(header.contains("#define MUI_ASSET_UI_FONT MUI_ASSET_MEM((const uint8_t *)0x08040000u)"));
        QVERIFY(header.contains("#define MUI_MEM_QSPI_BASE 0x90000000u"));
        QVERIFY(header.contains("#define MUI_PROJECT_WIDTH 320"));
    }

    void overflowIsAnError()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        p.memories[1].size = 64;                         // far too small for an image
        const ExportReport r = Exporter::run(p);
        QVERIFY(!r.ok);
        QVERIFY(r.errors.join(' ').contains("too small"));
        QVERIFY(r.memories.size() >= 2 && r.memories[1].overflow());
    }

    void badSourceIsReportedNotCrashed()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        p.resources[0].source = kRoot + "/resources/fonts/Ubuntu-Regular.ttf";   // a font as an image
        const ExportReport r = Exporter::run(p);
        QVERIFY(!r.ok);
        QVERIFY(!r.errors.isEmpty());
    }
};

QTEST_MAIN(ProjectTest)
#include "test_project.moc"
