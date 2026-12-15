// Checks that the exported C code draws what the canvas draws.
//
// CMake builds the fixture project into C, compiles it with the library, and
// runs it. The run leaves its framebuffers in files. This test renders the same
// screens with the runtime and compares the pixels.
#include <QtTest>
#include <QRegion>

#include "core/Document.h"
#include "core/XmlIO.h"
#include "render/Renderer.h"

class ExportTest : public QObject {
    Q_OBJECT
private slots:
    void exportedCodeDrawsTheCanvas() { compare("main.xml", EXPORT_RENDER_RAW); }

    // A tab view, a keyboard, and a dialog that the canvas draws open.
    void tabsKeyboardAndDialogMatch() { compare("widgets.xml", EXPORT_WIDGETS_RAW); }

    // A screen with an image matches everywhere except under the image.
    void imageScreenMatchesAroundTheImage() { compare("settings.xml", EXPORT_SETTINGS_RAW, "image"); }

private:
    static void compare(const char *screen, const char *rawPath, const char *skipTag = nullptr)
    {
        Document doc;
        QString err;
        QVERIFY2(XmlIO::load(doc, QStringLiteral(EXPORT_FIXTURE_DIR "/") + QLatin1String(screen), &err), qPrintable(err));
        const RenderResult want = Renderer::instance().render(doc);
        // The canvas draws a stand-in for an image, and the export draws the real one, so
        // the pixels from such an element to the corner of the screen are not compared.
        QRegion skip;
        if (skipTag) for (Node *n : doc.root()->children) if (n->tag == QLatin1String(skipTag)) { const QRect r = want.rects.value(n->uid); skip += QRect(r.topLeft(), QPoint(319, 239)); }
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
                if (!skip.contains(QPoint(x, y)) && (got.pixel(x, y) & 0xFFFFFF) != (ref.pixel(x, y) & 0xFFFFFF)) {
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
