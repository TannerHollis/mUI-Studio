// Tests for the project file and the resource exporter.
#include <QtTest>

#include "core/Exporter.h"
#include "core/Project.h"

namespace {
const QString kRoot = QStringLiteral(MGUI_ROOT_DIR);

void fill(Project &p, const QTemporaryDir &dir)
{
    p.create(dir.filePath("demo.mguiproj"), "demo");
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
    void fileRoundTrip()
    {
        QTemporaryDir dir;
        Project p;
        fill(p, dir);
        p.screens << "main.xml" << "settings.xml";
        p.display.swapBytes = true;
        QString err;
        QVERIFY2(p.save(&err), qPrintable(err));

        Project q;
        QVERIFY2(q.load(p.path(), &err), qPrintable(err));
        QCOMPARE(Project::toXml(q), Project::toXml(p));
        QCOMPARE(q.memories.size(), 2);
        QCOMPARE(q.memories[1].base, 0x90000000u);
        QCOMPARE(q.screens, QStringList({ "main.xml", "settings.xml" }));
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

        p.edit("Add screen", [](Project &q) { q.screens << "a.xml"; });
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
        QCOMPARE(p.screens, QStringList({ "a.xml" }));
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
        QVERIFY(header.contains("#define MG_ASSET_LOGO MG_ASSET_EXT(0x90000000u)"));
        QVERIFY(header.contains("#define MG_ASSET_UI_FONT MG_ASSET_MEM((const uint8_t *)0x08040000u)"));
        QVERIFY(header.contains("#define MG_MEM_QSPI_BASE 0x90000000u"));
        QVERIFY(header.contains("#define MG_PROJECT_WIDTH 320"));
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
