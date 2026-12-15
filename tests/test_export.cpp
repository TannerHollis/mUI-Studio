// Checks that the exported C code draws what the canvas draws.
//
// CMake builds the fixture project into C, compiles it with the library, and
// runs it. The run leaves its framebuffer in a file. This test renders the same
// screen with the runtime and compares the pixels.
#include <QtTest>

#include "core/Document.h"
#include "core/XmlIO.h"
#include "render/Renderer.h"

class ExportTest : public QObject {
    Q_OBJECT
private slots:
    void exportedCodeDrawsTheCanvas()
    {
        Document doc;
        QString err;
        QVERIFY2(XmlIO::load(doc, QStringLiteral(EXPORT_FIXTURE_DIR "/main.xml"), &err), qPrintable(err));
        const RenderResult want = Renderer::instance().render(doc);
        QVERIFY(!want.image.isNull());

        QFile f(QStringLiteral(EXPORT_RENDER_RAW));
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
            got.save(QStringLiteral(EXPORT_RENDER_RAW ".exported.png"));
            ref.save(QStringLiteral(EXPORT_RENDER_RAW ".canvas.png"));
        }
        QVERIFY2(different == 0, qPrintable(QStringLiteral("%1 pixels differ, the first at (%2, %3)").arg(different).arg(first % 320).arg(first / 320)));
    }
};

QTEST_MAIN(ExportTest)
#include "test_export.moc"
