// Checks that the exported C code draws what the canvas draws.
//
// CMake builds the fixture project into C, compiles it with the library, and
// runs it. The run leaves its framebuffers in files. This test renders the same
// screens with the runtime and compares the pixels.
#include <QtTest>


#include "core/Document.h"
#include "core/Project.h"
#include "core/XmlIO.h"
#include "render/Renderer.h"

class ExportTest : public QObject {
    Q_OBJECT
private slots:
    void exportedCodeDrawsTheCanvas() { compare("main.xml", EXPORT_RENDER_RAW); }

    // A tab view, a keyboard, and a dialog that the canvas draws open.
    void tabsKeyboardAndDialogMatch() { compare("widgets.xml", EXPORT_WIDGETS_RAW); }

    // A screen with an image: the canvas draws the project's own picture, as the export does.
    void imageScreenMatches() { compare("settings.xml", EXPORT_SETTINGS_RAW); }

private:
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
            got.save(QString::fromUtf8(rawPath) + QStringLiteral(".exported.png"));
            ref.save(QString::fromUtf8(rawPath) + QStringLiteral(".canvas.png"));
        }
        QVERIFY2(different == 0, qPrintable(QStringLiteral("%1 pixels differ, the first at (%2, %3)").arg(different).arg(first % 320).arg(first / 320)));
    }
};

QTEST_MAIN(ExportTest)
#include "test_export.moc"
