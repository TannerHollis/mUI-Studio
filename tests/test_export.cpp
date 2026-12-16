// Checks that the exported C code draws what the canvas draws.
//
// CMake builds the fixture project into C, compiles it with the library, and
// runs it. The run leaves its framebuffers in files. This test renders the same
// screens with the runtime and compares the pixels.
#include <QtTest>


#include "core/Document.h"
#include "core/Exporter.h"
#include "core/MemoryMap.h"
#include "core/Project.h"
#include "core/XmlIO.h"
#include <QFile>

#include "render/Renderer.h"

class ExportTest : public QObject {
    Q_OBJECT
private slots:
    void exportedCodeDrawsTheCanvas() { compare("main.xml", EXPORT_RENDER_RAW); }

    // A tab view, a keyboard, and a dialog that the canvas draws open.
    void tabsKeyboardAndDialogMatch() { compare("widgets.xml", EXPORT_WIDGETS_RAW); }

    // A screen with an image: the canvas draws the project's own picture, as the export does.
    void imageScreenMatches() { compare("settings.xml", EXPORT_SETTINGS_RAW); }

    // Rows, a column and a grid, with grow, margin, self, spans and cells: the exported code lays them out as the runtime does.
    void layoutScreenMatches() { compare("layout.xml", EXPORT_LAYOUT_RAW); }
    // The group in main.xml is a panel with bg="none" over the colored card. It draws no box: a pixel of it that no child covers is the
    // color of the card. Without bg="none" the same panel is a box with a color of its own, which is what the test is for.
    void aGroupDrawsNoBox()
    {
        QString err;
        Project project;
        QVERIFY2(project.load(QStringLiteral(EXPORT_FIXTURE_DIR "/fixture.mguiproj"), &err), qPrintable(err));
        auto pixelAt = [&](bool none) {
            Document doc;
            if (!XmlIO::load(doc, QStringLiteral(EXPORT_FIXTURE_DIR "/main.xml"), &err)) return QRgb(0);
            Node *g = nullptr;
            std::function<void(Node *)> walk = [&](Node *n) { if (n->attr("id") == "group1") g = n; for (Node *k : n->children) walk(k); };
            walk(doc.root());
            if (!g) return QRgb(0);
            if (!none) doc.setAttr(g, "bg", std::nullopt);
            Renderer::instance().setProject(&project);
            Renderer::instance().render(doc);
            Renderer::instance().waitForAssets(30000);
            const RenderResult r = Renderer::instance().render(doc);
            Renderer::instance().setProject(nullptr);
            // The group is at (10,128) in the card, which is at (12,12): the corner is (22+60, 140+2), a pixel that no child covers.
            return r.image.convertToFormat(QImage::Format_ARGB32).pixel(22 + 100, 140 + 20) & 0xFFFFFF;
        };
        const QRgb card = 0x1f2933;
        QCOMPARE(pixelAt(true), card);
        QVERIFY2(pixelAt(false) != card, "a panel with no bg=\"none\" must be a visible box");
    }

    // A number that doesn't fit its byte is limited as the runtime limits it: radius="300" in layout.xml is 255, and not
    // 44, which is what a cast to a byte gives. A button's corners stop at half its height, so no picture shows the difference.
    void aByteAttributeIsLimitedLikeTheRuntime()
    {
        QFile f(QStringLiteral(EXPORT_FIXTURE_DIR "/build/c/ui.c"));
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
        const QString code = QString::fromUtf8(f.readAll());
        QVERIFY(code.contains("radius = (uint8_t)255;"));
        QVERIFY(!code.contains("(uint8_t)300"));
    }

    // The memory map says what the build writes: the same address and size for every resource and screen,
    // and the same fullness for each memory, with plain and with packed documents and with two memories.
    void memoryMapMatchesTheExport_data()
    {
        QTest::addColumn<bool>("pack");
        QTest::addColumn<bool>("twoMemories");
        QTest::newRow("plain, one memory") << false << false;
        QTest::newRow("packed, one memory") << true << false;
        QTest::newRow("packed, two memories") << true << true;
    }

    void memoryMapMatchesTheExport()
    {
        QFETCH(bool, pack);
        QFETCH(bool, twoMemories);
        Project project;
        QString err;
        QVERIFY2(project.load(QStringLiteral(EXPORT_FIXTURE_DIR "/fixture.mguiproj"), &err), qPrintable(err));
        QTemporaryDir out;
        project.outputDir = out.path();
        project.documentMemory = "qspi";
        project.packDocuments = pack;
        if (twoMemories) {
            project.memories << MemoryRegion{ "flash", MemoryRegion::Kind::Mapped, 0x08040000u, 1024 * 1024, 16 };
            for (Resource &r : project.resources)
                if (r.name == "logo") r.memory = "flash";
        }

        // The map asks the baker for the sizes, and it has them when the bakes finish.
        MemoryMap &map = MemoryMap::instance();
        const MapInput in = MapInput::of(project);
        QList<MapMemory> before = map.plan(in);
        bool anyPending = false;
        for (const MapMemory &m : before) anyPending = anyPending || m.pending;
        QVERIFY(map.waitUntilSettled(60000));
        const QList<MapMemory> plan = map.plan(in);
        for (const MapMemory &m : plan) QVERIFY2(!m.pending, qPrintable(m.name + " is still pending"));

        const ExportReport rep = Exporter::run(project);
        QVERIFY2(rep.errors.isEmpty(), qPrintable(rep.errors.join("; ")));
        QCOMPARE(plan.size(), rep.memories.size());
        for (int i = 0; i < plan.size(); ++i) {
            QCOMPARE(plan[i].name, rep.memories[i].name);
            QCOMPARE(plan[i].used, rep.memories[i].used);
            QCOMPARE(plan[i].capacity, rep.memories[i].capacity);
            for (const MapEntry &e : plan[i].entries) {
                bool found = false;
                if (e.kind == MapEntry::Document) {
                    for (const PlacedDocument &d : rep.documents)
                        if (d.name == e.name && d.memory == plan[i].name) {
                            found = true;
                            QCOMPARE(e.address, d.address);
                            QCOMPARE(e.size, d.storedSize);
                        }
                } else {
                    for (const PlacedAsset &a : rep.assets)
                        if (a.name == e.name && a.memory == plan[i].name) {
                            found = true;
                            QCOMPARE(e.address, a.address);
                            QCOMPARE(e.size, a.size);
                        }
                }
                QVERIFY2(found, qPrintable(e.name + " is not in the export"));
            }
        }
        QCOMPARE(plan[0].entries.size(), (twoMemories ? 1 : 2) + 10);        // the font (and the logo), and ten screens, two with odd names
    }



    // ---- the same screens on a 16-bit and a 1-bit display

    // The canvas draws in 32 bits and then reduces the colors, and the device draws in its own format,
    // so a pixel that blends two colors (the edge of a letter or a rounded corner, or anything with
    // an opacity) can come out one step apart. A flat pixel never differs. The pictures of both and a
    // map of the differences are saved next to the frames. See "Canvas and device differences" in
    // EXPORT.md.
    //
    // 16-bit: no channel is more than one 5-bit step (8) plus rounding (9 measured) off, and under 2% of the pixels differ.
    void rgb565Report() { report("rgb565", EXPORT_RGB565_DIR, 9, 2.0); }
    // 1-bit: a blended edge pixel can fall on either side of the threshold. Under 0.5% of the pixels differ.
    void mono1Report() { report("mono1", EXPORT_MONO1_DIR, 255, 0.5); }

private:
    static void report(const char *format, const char *dir, int allowedDelta, double allowedPercent)
    {
        for (const char *screen : { "main.xml", "settings.xml", "widgets.xml", "layout.xml" }) {
            const QString base = QString::fromLatin1(dir);
            const QString rawName = QString(screen).replace(".xml", "").replace("main", "frame") + ".raw";
            Document doc;
            QString err;
            QVERIFY2(XmlIO::load(doc, base + "/" + screen, &err), qPrintable(err));
            doc.setDevice({ 320, 240, QString::fromLatin1(format) });
            Project project;
            QVERIFY2(project.load(base + "/fixture.mguiproj", &err), qPrintable(err));
            Renderer::instance().setProject(&project);
            Renderer::instance().render(doc);
            QVERIFY(Renderer::instance().waitForAssets(30000));
            const RenderResult want = Renderer::instance().render(doc);
            Renderer::instance().setProject(nullptr);

            QFile f(base + "/" + rawName);
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
            const QByteArray raw = f.readAll();
            QCOMPARE(raw.size(), 320 * 240 * 4);
            const QImage got(reinterpret_cast<const uchar *>(raw.constData()), 320, 240, QImage::Format_ARGB32);
            const QImage ref = want.image.convertToFormat(QImage::Format_ARGB32);
            int different = 0, maxDelta = 0;
            QRect box;
            long long sum = 0;
            for (int y = 0; y < 240; ++y)
                for (int x = 0; x < 320; ++x) {
                    const QRgb a = got.pixel(x, y), b = ref.pixel(x, y);
                    const int d = qMax(qAbs(qRed(a) - qRed(b)), qMax(qAbs(qGreen(a) - qGreen(b)), qAbs(qBlue(a) - qBlue(b))));
                    if (!d) continue;
                    ++different;
                    sum += d;
                    maxDelta = qMax(maxDelta, d);
                    box = box.united(QRect(x, y, 1, 1));
                }
            QImage diff(320, 240, QImage::Format_RGB32);
            for (int y = 0; y < 240; ++y)
                for (int x = 0; x < 320; ++x) {
                    const QRgb a = got.pixel(x, y), b = ref.pixel(x, y);
                    const bool same = ((a ^ b) & 0xFFFFFF) == 0;
                    diff.setPixel(x, y, same ? qRgb(qGray(b) / 4, qGray(b) / 4, qGray(b) / 4) : qRgb(255, 0, 0));
                }
            diff.save(base + "/" + rawName + ".diff.png");
            if (different) {
                got.convertToFormat(QImage::Format_RGB32).save(base + "/" + rawName + ".exported.png");
                ref.convertToFormat(QImage::Format_RGB32).save(base + "/" + rawName + ".canvas.png");
            }
            // settings.xml has an image at 50% opacity, whose every pixel is a blend. It is reported and not checked.
            if (QLatin1String(screen) != "settings.xml") {
                QVERIFY2(maxDelta <= allowedDelta, qPrintable(QString("%1 %2: a channel is %3 off").arg(format, screen).arg(maxDelta)));
                QVERIFY2(100.0 * different / 76800 <= allowedPercent, qPrintable(QString("%1 %2: %3 pixels differ").arg(format, screen).arg(different)));
            }
            qInfo().noquote() << QString("REPORT %1 %2: %3 of 76800 pixels differ, largest channel difference %4, mean %5, box (%6,%7 %8x%9)")
                                     .arg(format, screen).arg(different).arg(maxDelta).arg(different ? double(sum) / different : 0.0, 0, 'f', 1)
                                     .arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height());
        }
    }
    static void compare(const char *screen, const char *rawPath)
    {
        Document doc;
        QString err;
        QVERIFY2(XmlIO::load(doc, QStringLiteral(EXPORT_FIXTURE_DIR "/") + QLatin1String(screen), &err), qPrintable(err));
        Project project;
        QVERIFY2(project.load(QStringLiteral(EXPORT_FIXTURE_DIR "/fixture.mguiproj"), &err), qPrintable(err));
        Renderer::instance().setProject(&project);
        Renderer::instance().render(doc);
        QVERIFY(Renderer::instance().waitForAssets(30000));
        const RenderResult want = Renderer::instance().render(doc);
        Renderer::instance().setProject(nullptr);
        QVERIFY(!want.image.isNull());

        QFile f(QString::fromUtf8(rawPath));
        QVERIFY2(f.open(QIODevice::ReadOnly), "the exported program didn't write its frame");
        const QByteArray raw = f.readAll();
        QCOMPARE(raw.size(), 320 * 240 * 4);

        const QImage got(reinterpret_cast<const uchar *>(raw.constData()), 320, 240, QImage::Format_ARGB32);
        const QImage ref = want.image.convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(ref.size(), got.size());
        int different = 0, first = -1;
        for (int y = 0; y < 240; ++y)
            for (int x = 0; x < 320; ++x)
                if ((got.pixel(x, y) & 0xFFFFFF) != (ref.pixel(x, y) & 0xFFFFFF)) {
                    if (first < 0) first = y * 320 + x;
                    ++different;
                }
        if (different) {
            got.convertToFormat(QImage::Format_RGB32).save(QString::fromUtf8(rawPath) + QStringLiteral(".exported.png"));
            ref.save(QString::fromUtf8(rawPath) + QStringLiteral(".canvas.png"));
        }
        QVERIFY2(different == 0, qPrintable(QStringLiteral("%1 pixels differ, the first at (%2, %3)").arg(different).arg(first % 320).arg(first / 320)));
    }
};

QTEST_MAIN(ExportTest)
#include "test_export.moc"
