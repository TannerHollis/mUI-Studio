// The screen bundle that Build Bundle writes: its settings, its files, and what stops it.
#include <QtTest>

#include "core/BundleBuilder.h"
#include "core/Project.h"

extern "C" {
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
        QVERIFY(mg_bundle_find(&b, "menu", MG_BUNDLE_XML, &screen, &size));
        QCOMPARE(QByteArray(reinterpret_cast<const char *>(screen.mem), int(size)), read("menu.xml"));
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

    void newScriptsAreSaidToBeLeftOut()
    {
        Project p;
        make(p);
        QVERIFY(BundleBuilder::run(p).warnings.isEmpty());
        file("menu.xml", "<screen><script type=\"mgs\"/></screen>");
        QVERIFY(BundleBuilder::run(p).warnings.join(' ').contains("mgs"));
    }
};

QTEST_MAIN(BundleTest)
#include "test_bundle.moc"
