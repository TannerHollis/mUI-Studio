// SPDX-License-Identifier: GPL-3.0-only
// The screen bundle that Build Bundle writes: its settings, its files, and what stops it.
#include <QtTest>

#include "core/Exporter.h"
#include "core/StaticExporter.h"
#include "core/BundleBuilder.h"
#include "core/Project.h"

extern "C" {
#include "mui/mui_sc.h"
#include "mui/mui_bundle.h"
}

class BundleTest : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    void file(const QString &name, const QByteArray &text)
    {
        QFile f(m_dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text);
    }
    QByteArray read(const QString &name)
    {
        QFile f(m_dir.filePath(name));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    void reread(Project &p)
    {
        p.screens = QStringList{ "main.screen", "menu.screen" };
        p.inlineScreenFiles(nullptr);
    }
    // A project with two screens and two memories, and no resources, so it needs no baker.
    void make(Project &p)
    {
        file("main.screen", "<mui><label text=\"Hi\"/></mui>");
        file("menu.screen", "<mui/>");
        p.create(m_dir.filePath("t.muiproj"), "T");
        p.screens = QStringList{ "main.screen", "menu.screen" };
        QVERIFY2(p.inlineScreenFiles(nullptr), "the screens of the test");
        p.memories = { { "flash", MemoryRegion::Kind::Mapped, 0x08000000u, 65536, 4 },
                       { "qspi", MemoryRegion::Kind::External, 0, 65536, 4096 } };
        p.resources.clear();
    }

private slots:
    void init() { QDir(m_dir.filePath("build")).removeRecursively(); }

    void theSettingsAreSavedWithTheProjectAndUndo()
    {
        Project p;
        make(p);
        QString error;
        p.edit("bundle", [](Project &q) {
            q.bundle.split = true;
            q.bundle.memory = "flash";
            q.bundle.sectionMemory[2] = "qspi";
        });
        QVERIFY2(p.save(&error), qPrintable(error));
        Project again;
        QVERIFY2(again.load(p.path(), &error), qPrintable(error));
        QVERIFY(again.bundle.split);
        QCOMPARE(again.bundle.memory, QString("flash"));
        QCOMPARE(again.bundle.sectionMemory[2], QString("qspi"));
        p.undo()->undo();
        QVERIFY(!p.bundle.split);
        QVERIFY(p.bundle.memory.isEmpty());
        again.bundle.sectionMemory[0] = "gone";
        QVERIFY(again.validate().join(' ').contains("gone"));
    }

    void oneFileHoldsTheScreens()
    {
        Project p;
        make(p);
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        const QByteArray bin = read("build/bundle/bin/ui.bin");
        QVERIFY(!bin.isEmpty());
        mui_bundle_t b;
        const mui_asset_t at = MUI_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mui_bundle_open(&b, &at));
        mui_asset_t screen;
        uint32_t size = 0;
        QVERIFY(mui_bundle_find(&b, "menu", MUI_BUNDLE_SCREEN, &screen, &size));
        const QByteArray xml = read("menu.screen");
        uint8_t *compiled = nullptr;
        uint32_t compiledSize = 0;
        char why[96];
        QVERIFY(mui_bundle_compile_screen(xml.constData(), size_t(xml.size()), &compiled, &compiledSize, why));
        const QByteArray expected(reinterpret_cast<const char *>(compiled), qsizetype(compiledSize));
        free(compiled);
        QVERIFY(mui_bundle_find(&b, "menu", MUI_BUNDLE_SCREEN, &screen, &size));
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(screen.mem), int(size)), expected);
        // No memory is chosen, so the header gives no address.
        QVERIFY(!read("build/bundle/bin/ui_bundle.h").contains("MUI_UI_ADDR"));
        QVERIFY(read("build/bundle/c/ui_bundle_data.c").contains("MUI_SCREENS_SECTION static const union"));
    }

    void theAddressFollowsTheMemory()
    {
        Project p;
        make(p);
        p.bundle.memory = "flash";
        QVERIFY(BundleBuilder::run(p).ok);
        QVERIFY(read("build/bundle/bin/ui_bundle.h").contains("#define MUI_UI_FILE MUI_ASSET_MEM((const uint8_t *)0x08000000u)"));
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/ui_storage.c")));
    }

    void aSplitBundleNeedsMemoriesAndKeepsTheStorageDriver()
    {
        Project p;
        make(p);
        p.bundle.split = true;
        BundleReport r = BundleBuilder::run(p);
        QVERIFY(!r.ok);
        QVERIFY(r.files.isEmpty());

        p.bundle.memory = "flash";
        p.bundle.sectionMemory[0] = "qspi";
        r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        QCOMPARE(r.blocks.size(), 2);
        QCOMPARE(r.blocks[0].address, 0x08000000u);
        QCOMPARE(r.blocks[1].memory, QString("qspi"));
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/ui.bin")));
        QVERIFY(read("build/bundle/bin/ui_bundle.c").contains("MUI_ASSET_EXT(0x00000000u)"));
        file("build/bundle/bin/ui_storage.c", "mine");
        QVERIFY(BundleBuilder::run(p).ok);
        QCOMPARE(read("build/bundle/bin/ui_storage.c"), QByteArray("mine"));

        // Back to one file: the split files go.
        p.bundle.split = false;
        QVERIFY(BundleBuilder::run(p).ok);
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/ui_screens.bin")));
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/ui_bundle.c")));
    }

    void aBundleThatDoesNotFitWritesNothing()
    {
        Project p;
        make(p);
        p.bundle.memory = "flash";
        p.memories[0].size = 16;
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY(!r.ok);
        QVERIFY(r.errors.join(' ').contains("too small"));
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/ui.bin")));
    }

    void theScriptsAreCompiledIntoTheBundle()
    {
        Project p;
        make(p);
        file("global.muis", "int base() { return 40; }\n");
        file("board.muis", "board int adc_read(int channel);\n");
        file("menu.screen", "<mui><label id=\"status\"/><script type=\"muis\" name=\"logic\">"
                         "int answer() { return base() + 2; }\nvoid show() { status->text = \"x\"; }</script></mui>");
        p.globalScript = "global.muis";
        p.boardFile = "board.muis";
        reread(p);
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        QVERIFY(read("build/bundle/board_api.h").contains("board_adc_read"));
        QVERIFY(read("build/bundle/board_api.c").contains("adc_read"));

        const QByteArray bin = read("build/bundle/bin/ui.bin");
        mui_bundle_t b;
        const mui_asset_t at = MUI_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mui_bundle_open(&b, &at));
        QCOMPARE(int(mui_bundle_screen(&b, "main")), 0);
        QCOMPARE(int(mui_bundle_screen(&b, "menu")), 1);
        mui_asset_t code;
        uint32_t size = 0;
        QVERIFY(mui_bundle_find(&b, "main", MUI_BUNDLE_SCRIPT, &code, &size));

        // The image needs the board table of the declarations, so compile the same scripts without it to run them.
        p.boardFile.clear();
        QVERIFY(BundleBuilder::run(p).ok);
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/board_api.c")));
        const QByteArray plain = read("build/bundle/bin/ui.bin");
        const mui_asset_t again = MUI_ASSET_MEM(reinterpret_cast<const uint8_t *>(plain.constData()));
        QVERIFY(mui_bundle_open(&b, &again));
        QVERIFY(mui_bundle_find(&b, "main", MUI_BUNDLE_SCRIPT, &code, &size));
        // "main" is the first part of the image. The VM asks for the code of a screen, which is the entry "@<number>".
        mui_sc_hooks_t hooks{};
        hooks.user = &b;
        hooks.screen = [](unsigned screen, uint32_t length, void *user) -> const void * {
            const QByteArray name = "@" + QByteArray::number(screen);
            mui_asset_t a;
            uint32_t n = 0;
            return mui_bundle_find(static_cast<mui_bundle_t *>(user), name.constData(), MUI_BUNDLE_SCRIPT, &a, &n) && n == length ? a.mem : nullptr;
        };
        mui_sc_vm_t vm;
        quint32 memory[256];
        QCOMPARE(mui_sc_init(&vm, code.mem, size, memory, sizeof memory, nullptr, 0, &hooks), MUI_SC_OK);
        QCOMPARE(mui_sc_enter(&vm, mui_bundle_screen(&b, "menu")), MUI_SC_OK);
        mui_sc_value_t out;
        QCOMPARE(mui_sc_call(&vm, "answer", "i", nullptr, &out), MUI_SC_OK);
        QCOMPARE(out.i, 42);
    }

    // A data file is an asset as it is: an entry of the bundle with its CRC, and const arrays with a table in the C export.
    void dataFilesAreAssets()
    {
        Project p;
        make(p);
        const QByteArray bytes("\x01\x02\x03\x04\x05", 5);
        file("table.bin", bytes);
        Resource r;
        r.name = "table";
        r.kind = Project::kindOf("table.bin");
        QCOMPARE(r.kind, Resource::Kind::Data);
        r.source = "table.bin";
        r.memory = "flash";
        p.resources = { r };
        p.bundle.split = true;
        p.bundle.memory = "flash";
        p.bundle.sectionMemory[4] = "qspi";
        QString error;
        QVERIFY2(p.save(&error), qPrintable(error));
        Project again;
        QVERIFY2(again.load(p.path(), &error), qPrintable(error));
        QCOMPARE(again.resources.first().kind, Resource::Kind::Data);
        QCOMPARE(again.bundle.sectionMemory[4], QString("qspi"));
        const QString code = "<mui><label id='out'/><script type='muis'>int n; void go() { n = asset_size(asset(\"table\")); }</script></mui>";
        p.screenText["main"] = "<mui/>";                        // the C export reads the screens strictly
        p.screenText["menu"] = code;
        const BundleReport b = BundleBuilder::run(p);
        QVERIFY2(b.ok, qPrintable(b.errors.join('\n')));
        const QByteArray table = read("build/bundle/bin/ui_table.bin");
        QVERIFY(table.size() > 0 && !read("build/bundle/bin/ui_scripts.bin").isEmpty());
        const QByteArray data = read("build/bundle/bin/ui_data.bin");
        QVERIFY(data.startsWith(bytes) && data.size() >= bytes.size() + 4);
        const StaticExportReport c = StaticExporter::run(p, StaticExportOptions());
        QVERIFY2(c.ok, qPrintable(c.errors.join('\n')));
        const QString assets = QString::fromUtf8(read("build/c/ui_assets.c"));
        QVERIFY2(assets.contains("ui_data_table[9]") && assets.contains("muis_asset_read") && assets.contains("{ \"table\", MUI_ASSET_MEM(ui_data_table), 5u }"), qPrintable(assets));
        QVERIFY(read("build/c/ui_assets.h").contains("UI_DATA_TABLE_SIZE 5u"));

        // Build Resources puts it in the .bin of its memory, followed by its CRC.
        const ExportReport built = Exporter::run(p);
        QVERIFY2(built.ok, qPrintable(built.errors.join('\n')));
        QCOMPARE(built.assets.size(), 1);
        QCOMPARE(built.assets[0].size, 9u);
        QVERIFY(read("build/flash.bin").mid(int(built.assets[0].address - 0x08000000u)).startsWith(bytes));

        p.screenText["menu"] = QString(code).replace("asset(\"table\")", "asset(\"tabel\")");
        const BundleReport wrong = BundleBuilder::run(p);
        QVERIFY(!wrong.ok);
        QVERIFY2(wrong.errors.join(' ').contains("tabel"), qPrintable(wrong.errors.join('\n')));
    }

    // The code of each screen is a script entry of its own, next to the shared one.
    void theScriptsOfAScreenAreTheirOwnAsset()
    {
        Project p;
        make(p);
        p.screenText["menu"] = "<mui><label id='out'/><script type='muis'>int n; void go() { n++; }</script></mui>";
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        const QByteArray bin = read("build/bundle/bin/ui.bin");
        mui_bundle_t b;
        const mui_asset_t file = MUI_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mui_bundle_open(&b, &file));
        mui_asset_t a;
        uint32_t size = 0;
        QVERIFY(mui_bundle_find(&b, "main", MUI_BUNDLE_SCRIPT, &a, &size) && size > 0);
        QVERIFY(mui_bundle_find(&b, "@1", MUI_BUNDLE_SCRIPT, &a, &size) && size > 0);
    }

    void templatesAreAssetsOfTheBundle()
    {
        Project p;
        make(p);
        p.templates = { "#Row" };
        p.screenText.insert("#Row", "<mui><panel w='90' h='20'><label id='title'>x</label></panel></mui>");
        BundleReport r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        const QByteArray bin = read("build/bundle/bin/ui.bin");
        mui_bundle_t b;
        const mui_asset_t file = MUI_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mui_bundle_open(&b, &file));
        mui_asset_t a;
        uint32_t size = 0;
        QVERIFY(mui_bundle_find(&b, "Row", MUI_BUNDLE_TEMPLATE, &a, &size) && size > 0);
        QVERIFY(!mui_bundle_find(&b, "Row", MUI_BUNDLE_SCREEN, &a, &size));

        p.screenText["#Row"] = "<mui><panel/><panel/></mui>";
        r = BundleBuilder::run(p);
        QVERIFY2(r.errors.join(' ').contains("Row"), qPrintable(r.errors.join(' ')));
    }

    void aScriptMistakeNamesTheScriptAndWritesNothing()
    {
        Project p;
        make(p);
        file("menu.screen", "<mui><script type=\"muis\" name=\"logic\">\nvoid f() { nothing(); }</script></mui>");
        reread(p);
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join(' ').contains("menu, script “logic”, line 1"), qPrintable(r.errors.join('\n')));
        QVERIFY(r.files.isEmpty());
    }
};

QTEST_MAIN(BundleTest)
#include "test_bundle.moc"
