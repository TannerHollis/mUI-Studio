// Tests for the project file and the resource exporter.
#include <QtTest>

#include "core/Exporter.h"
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

    void screenNamesBecomeSafeMacros_data()
    {
        QTest::addColumn<bool>("pack");
        QTest::newRow("plain") << false;
        QTest::newRow("packed") << true;
    }
    void screenNamesBecomeSafeMacros()
    {
        QFETCH(bool, pack);
        QTemporaryDir dir;
        const QStringList names = { "main-menu.xml", "my screen.xml", "1st.xml" };
        writeScreens(dir, names);
        Project p;
        const ExportReport rep = exportDocuments(p, dir, pack, names);
        QVERIFY2(rep.ok, qPrintable(rep.errors.join("\n")));
        QFile h(rep.headerPath);
        QVERIFY(h.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(h.readAll());
        for (const char *macro : { "MUI_DOC_MAIN_MENU_ADDR", "MUI_DOC_MY_SCREEN_ADDR", "MUI_DOC_1ST_ADDR", "MUI_DOC_MY_SCREEN_SIZE" })
            QVERIFY2(text.contains(macro), macro);
        // No macro name holds a hyphen or a space.
        static const QRegularExpression bad("#define\\s+MUI_DOC_\\w*[^\\w\\s]");
        QVERIFY2(!text.contains(bad), qPrintable(text));
        QVERIFY(!text.contains("MUI_DOC_MAIN-MENU"));
        QVERIFY(!text.contains("MUI_DOC_MY SCREEN"));
    }

    void twoScreensThatBecomeTheSameMacroAreAnError()
    {
        QTemporaryDir dir;
        const QStringList names = { "my screen.xml", "my-screen.xml" };
        writeScreens(dir, names);
        Project p;
        const ExportReport rep = exportDocuments(p, dir, false, names);
        QVERIFY(!rep.ok);
        const QString all = rep.errors.join("\n");
        QVERIFY2(all.contains("my screen") && all.contains("my-screen") && all.contains("MUI_DOC_MY_SCREEN"), qPrintable(all));
    }

    // The C export names the symbols of a screen from its file name too: they are made safe, and a clash is reported.
    void theCExportMakesScreenNamesSafe()
    {
        QTemporaryDir dir;
        const QStringList names = { "main-menu.xml", "my screen.xml" };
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

        writeScreens(dir, { "other-one.xml", "other one.xml" });
        p.screens = { "other-one.xml", "other one.xml" };
        QVERIFY2(p.inlineScreenFiles(nullptr), "the screens of the test");
        const StaticExportReport clash = StaticExporter::run(p, options);
        QVERIFY(!clash.ok);
        QVERIFY2(clash.errors.join("\n").contains("Two screens"), qPrintable(clash.errors.join("\n")));
    }

    void theCExportRefusesWhatItCannotRun()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("t.muiproj"), "t");
        p.screens = QStringList{ "a.xml" };
        p.resources.clear();
        StaticExportOptions options;
        options.exportAssets = false;
        auto errors = [&](const QByteArray &xml) {
            QFile f(dir.filePath("a.xml"));
            if (!f.open(QIODevice::WriteOnly)) return QString("no file");
            f.write(xml);
            f.close();
            p.screens = QStringList{ "a.xml" };
            p.inlineScreenFiles(nullptr);
            return StaticExporter::run(p, options).errors.join('\n');
        };
        const QByteArray typed = "<script type=\"muis\">void two(int a, int b) { }</script>";
        QVERIFY(errors("<mui><button onclick=\"two\"/>" + typed + "</mui>").contains("nothing, or the element"));
        QVERIFY(errors("<mui>" + typed + "<script>print(1)</script></mui>").contains("one script language"));
        QVERIFY(errors("<mui><script type=\"muis\">void f() { gone(); }</script></mui>").contains("a, script"));
        QVERIFY(errors("<mui><panel id=\"list\"/><script type=\"muis\">void f() { list->add(\"<label/>\"); }</script></mui>").contains("XML runtime"));
        QVERIFY(errors("<mui><tooltip for=\"b\"/><button id=\"b\"/></mui>").contains("element before it"));
        QVERIFY(errors("<mui><button id=\"b\"/><scrollbar for=\"b\"/></mui>").contains("scroll view before it"));
    }

    void theScreenStyleIsSavedDrawnAndExported()
    {
        QTemporaryDir dir;
        Project p;
        p.create(dir.filePath("s.muiproj"), "s");
        p.screens = QStringList{ "a.xml" };
        p.resources.clear();
        QFile f(dir.filePath("a.xml"));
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
                "  <screen src=\"old.xml\"/>\n"
                "  <scripts global=\"global.mgs\"/>\n"
                "</mguiproj>\n");
        f.close();
        QFile s(dir.filePath("old.xml"));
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
        QVERIFY2(XmlIO::load(doc, dir.filePath("old.xml"), &err), qPrintable(err));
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

    // ---- runtime documents, plain and packed

    // Puts every screen of a project in a memory as a document, and returns the report.
    static ExportReport exportDocuments(Project &p, const QTemporaryDir &dir, bool pack, const QStringList &screens)
    {
        p.create(dir.filePath("docs.muiproj"), "docs");
        p.display.width = 320; p.display.height = 240; p.display.format = "argb8888";
        p.memories = { { "qspi", MemoryRegion::Kind::External, 0x90000000u, 1024 * 1024, 16 } };
        p.screens = screens;
        p.inlineScreenFiles(nullptr);
        p.documentMemory = "qspi";
        p.packDocuments = pack;
        return Exporter::run(p);
    }

    void packedDocumentsRoundTripThroughTheRuntimesDecoder()
    {
        QTemporaryDir dir;
        QStringList screens;
        // Twelve screens, about 15 KB, so that packing saves more than the loader costs.
        for (int copy = 0; copy < 4; ++copy)
            for (const char *name : { "main", "settings", "widgets" }) {
                const QString to = QString("%1%2.xml").arg(name).arg(copy);
                QVERIFY(QFile::copy(QString(MUI_ROOT_DIR "/studio/tests/export/%1.xml").arg(name), dir.filePath(to)));
                screens << to;
            }
        Project p;
        const ExportReport rep = exportDocuments(p, dir, true, screens);
        QVERIFY2(rep.errors.isEmpty(), qPrintable(rep.errors.join("; ")));
        QCOMPARE(rep.documents.size(), 12);

        // Read the packed documents back from the memory image, at the addresses in the report.
        QFile bin(rep.memories.value(0).binPath);
        QVERIFY(bin.open(QIODevice::ReadOnly));
        const QByteArray image = bin.readAll();
        qint64 original = 0, stored = 0;
        for (const PlacedDocument &d : rep.documents) {
            QVERIFY(d.packed);
            original += d.originalSize;
            stored += d.storedSize;
            const QByteArray packed = image.mid(int(d.address - 0x90000000u), int(d.storedSize));
            QVERIFY(packed.startsWith("MZ"));

            // The runtime's own decoder loads it, and the picture is the one that the plain document gives.
            Document doc;
            QString err;
            QVERIFY2(XmlIO::load(doc, dir.filePath(d.name + ".xml"), &err), qPrintable(err));
            doc.setDevice({ 320, 240, "argb8888" });
            const RenderResult want = Renderer::instance().render(doc);
            const RenderResult got = Renderer::instance().renderPacked(packed, doc.device());
            QVERIFY2(got.problems.isEmpty(), qPrintable(got.problems.join("; ")));
            QVERIFY2(got.image == want.image, qPrintable(d.name + ": the packed document draws differently"));
        }
        QVERIFY(stored < original);
        qInfo() << "PACKED" << original << "bytes to" << stored;
        // Twelve documents save more than the loader costs, so there is no warning.
        QVERIFY2(rep.warnings.isEmpty(), qPrintable(rep.warnings.join("; ")));
        QVERIFY(std::any_of(rep.log.begin(), rep.log.end(), [](const QString &l) { return l.startsWith("Documents:"); }));

        // A damaged document is refused and doesn't crash.
        QByteArray bad = image.mid(int(rep.documents[0].address - 0x90000000u), int(rep.documents[0].storedSize));
        bad[bad.size() / 2] = char(bad[bad.size() / 2] ^ 0x55);
        const RenderResult refused = Renderer::instance().renderPacked(bad, { 320, 240, "argb8888" });
        QVERIFY(!refused.problems.isEmpty());

        // The addresses go in assets.h, and they match.
        QFile header(rep.headerPath);
        QVERIFY(header.open(QIODevice::ReadOnly));
        const QString h = QString::fromUtf8(header.readAll());
        QVERIFY(h.contains("MUI_DOC_MAIN0_SIZE " + QString::number(rep.documents[0].storedSize) + "u"));
        QVERIFY(h.contains("MUI_DOC_MAIN0_ORIGINAL_SIZE"));
        // And the settings survive a save and a load.
        QString err;
        QVERIFY(p.save(&err));
        Project q;
        QVERIFY(q.load(p.path(), &err));
        QCOMPARE(q.documentMemory, QString("qspi"));
        QVERIFY(q.packDocuments);
    }

    void packingASmallDocumentSaysItIsNotWorthIt()
    {
        QTemporaryDir dir;
        QFile f(dir.filePath("tiny.xml"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<mui width=\"320\" height=\"240\"><label id=\"a\" x=\"4\" y=\"4\">Hello</label><button id=\"b\" x=\"4\" y=\"30\">OK</button></mui>");
        f.close();
        Project p;
        const ExportReport rep = exportDocuments(p, dir, true, { "tiny.xml" });
        QVERIFY2(rep.errors.isEmpty(), qPrintable(rep.errors.join("; ")));
        QCOMPARE(rep.documents.size(), 1);
        QVERIFY2(rep.warnings.join(" ").contains("isn't worth it"), qPrintable(rep.warnings.join("; ")));
        QVERIFY(rep.documents[0].storedSize <= rep.documents[0].originalSize + 9);       // never much bigger: the header is 9 bytes

        // Without packing, the documents are plain, and there is nothing to warn about.
        const ExportReport plain = exportDocuments(p, dir, false, { "tiny.xml" });
        QVERIFY(plain.warnings.isEmpty());
        QVERIFY(!plain.documents[0].packed);
        QCOMPARE(plain.documents[0].storedSize, plain.documents[0].originalSize);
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
