// The screen bundle that Build Bundle writes: its settings, its files, and what stops it.
#include <QtTest>

#include "core/BundleBuilder.h"
#include "core/Project.h"

extern "C" {
#include "mg_sc.h"
#include "mgui/mg_bundle.h"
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
    // A project with two screens and two memories, and no resources, so it needs no baker.
    void make(Project &p)
    {
        file("main.xml", "<screen><label text=\"Hi\"/></screen>");
        file("menu.xml", "<screen/>");
        p.create(m_dir.filePath("t.mguiproj"), "T");
        p.screens = QStringList{ "main.xml", "menu.xml" };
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
        mg_bundle_t b;
        const mg_asset_t at = MG_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mg_bundle_open(&b, &at));
        mg_asset_t screen;
        uint32_t size = 0;
        QVERIFY(mg_bundle_find(&b, "menu", MG_BUNDLE_SCREEN, &screen, &size));
        QVERIFY(!mg_bundle_find(&b, "menu", MG_BUNDLE_XML, &screen, &size));
        const QByteArray xml = read("menu.xml");
        uint8_t *compiled = nullptr;
        uint32_t compiledSize = 0;
        char why[96];
        QVERIFY(mg_bundle_compile_screen(xml.constData(), size_t(xml.size()), &compiled, &compiledSize, why));
        const QByteArray expected(reinterpret_cast<const char *>(compiled), qsizetype(compiledSize));
        free(compiled);
        QVERIFY(mg_bundle_find(&b, "menu", MG_BUNDLE_SCREEN, &screen, &size));
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(screen.mem), int(size)), expected);
        // No memory is chosen, so the header gives no address.
        QVERIFY(!read("build/bundle/bin/ui_bundle.h").contains("MGUI_UI_ADDR"));
        QVERIFY(read("build/bundle/c/mgui_bundle.c").contains("MGUI_SCREENS_SECTION static const union"));
    }

    void theAddressFollowsTheMemory()
    {
        Project p;
        make(p);
        p.bundle.memory = "flash";
        QVERIFY(BundleBuilder::run(p).ok);
        QVERIFY(read("build/bundle/bin/ui_bundle.h").contains("#define MGUI_UI_FILE MG_ASSET_MEM((const uint8_t *)0x08000000u)"));
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/bin/mgui_storage.c")));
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
        QVERIFY(read("build/bundle/bin/ui_bundle.c").contains("MG_ASSET_EXT(0x00000000u)"));
        file("build/bundle/bin/mgui_storage.c", "mine");
        QVERIFY(BundleBuilder::run(p).ok);
        QCOMPARE(read("build/bundle/bin/mgui_storage.c"), QByteArray("mine"));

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
        file("global.mgs", "int base() { return 40; }\n");
        file("board.mgs", "board int adc_read(int channel);\n");
        file("menu.xml", "<screen><label id=\"status\"/><script type=\"mgs\" name=\"logic\">"
                         "int answer() { return base() + 2; }\nvoid show() { status->text = \"x\"; }</script></screen>");
        p.globalScript = "global.mgs";
        p.boardFile = "board.mgs";
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY2(r.ok, qPrintable(r.errors.join('\n')));
        QVERIFY(read("build/bundle/board_api.h").contains("board_adc_read"));
        QVERIFY(read("build/bundle/board_api.c").contains("adc_read"));

        const QByteArray bin = read("build/bundle/bin/ui.bin");
        mg_bundle_t b;
        const mg_asset_t at = MG_ASSET_MEM(reinterpret_cast<const uint8_t *>(bin.constData()));
        QVERIFY(mg_bundle_open(&b, &at));
        QCOMPARE(int(mg_bundle_screen(&b, "main")), 0);
        QCOMPARE(int(mg_bundle_screen(&b, "menu")), 1);
        mg_asset_t code;
        uint32_t size = 0;
        QVERIFY(mg_bundle_find(&b, "main", MG_BUNDLE_SCRIPT, &code, &size));

        // The image needs the board table of the declarations, so compile the same scripts without it to run them.
        p.boardFile.clear();
        QVERIFY(BundleBuilder::run(p).ok);
        QVERIFY(!QFile::exists(m_dir.filePath("build/bundle/board_api.c")));
        const QByteArray plain = read("build/bundle/bin/ui.bin");
        const mg_asset_t again = MG_ASSET_MEM(reinterpret_cast<const uint8_t *>(plain.constData()));
        QVERIFY(mg_bundle_open(&b, &again));
        QVERIFY(mg_bundle_find(&b, "main", MG_BUNDLE_SCRIPT, &code, &size));
        mg_sc_vm_t vm;
        quint32 memory[256];
        QCOMPARE(mg_sc_init(&vm, code.mem, size, memory, sizeof memory, nullptr, 0, nullptr), MG_SC_OK);
        QCOMPARE(mg_sc_enter(&vm, mg_bundle_screen(&b, "menu")), MG_SC_OK);
        mg_sc_value_t out;
        QCOMPARE(mg_sc_call(&vm, "answer", "i", nullptr, &out), MG_SC_OK);
        QCOMPARE(out.i, 42);
    }

    void aScriptMistakeNamesTheScriptAndWritesNothing()
    {
        Project p;
        make(p);
        file("menu.xml", "<screen><script type=\"mgs\" name=\"logic\">\nvoid f() { nothing(); }</script></screen>");
        const BundleReport r = BundleBuilder::run(p);
        QVERIFY(!r.ok);
        QVERIFY2(r.errors.join(' ').contains("menu, script “logic”, line 1"), qPrintable(r.errors.join('\n')));
        QVERIFY(r.files.isEmpty());
    }
};

QTEST_MAIN(BundleTest)
#include "test_bundle.moc"
