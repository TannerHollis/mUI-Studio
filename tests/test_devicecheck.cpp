// Tests "Check against device": the frame that the exported program draws is the one that the export tests already
// check, a build that fails is reported with the compiler's words, and an unchanged screen comes from the cache.
//
// The tests need a C compiler. Without one they skip, and say why.
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "core/DeviceCheck.h"
#include "core/FrameDiff.h"
#include "core/Project.h"
#include "core/Toolchain.h"

namespace {

QImage readRaw(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() != 320 * 240 * 4) return {};
    const QByteArray raw = f.readAll();
    return QImage(reinterpret_cast<const uchar *>(raw.constData()), 320, 240, QImage::Format_ARGB32).copy();
}

}  // namespace

class DeviceCheckTest : public QObject {
    Q_OBJECT
private:
    QTemporaryDir m_cache;

    DeviceCheckResult run(DeviceCheck &dc, const DeviceCheckRequest &request, int timeoutMs = 240000)
    {
        QSignalSpy spy(&dc, &DeviceCheck::finished);
        dc.start(request);
        if (spy.isEmpty()) spy.wait(timeoutMs);
        return spy.isEmpty() ? DeviceCheckResult() : qvariant_cast<DeviceCheckResult>(spy.first().first());
    }

    void frameMatchesHarness(const char *dir, const QString &screen, const QString &raw)
    {
        const Toolchain tc = Toolchain::find();
        if (!tc.ok()) QSKIP(qPrintable("No C compiler, so the device check can't build: " + tc.problem));
        Project project;
        QString error;
        QVERIFY2(project.load(QString::fromLatin1(dir) + "/fixture.mguiproj", &error), qPrintable(error));
        DeviceCheck dc;
        dc.setCacheDir(m_cache.path());
        const DeviceCheckResult r = run(dc, DeviceCheckRequest::of(project, {}, screen));
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.frame.size(), QSize(320, 240));
        const QImage want = readRaw(QString::fromLatin1(dir) + "/" + raw);
        QVERIFY2(!want.isNull(), qPrintable("the export test didn't leave " + raw));
        const FrameDiff::Stats s = FrameDiff::compare(r.frame, want);
        QVERIFY2(s.different == 0, qPrintable(QString("%1 of %2 pixels differ from the export test's frame, by up to %3")
                                                  .arg(s.different).arg(s.pixels).arg(s.maxDelta)));
    }

private slots:
    void initTestCase() { qRegisterMetaType<DeviceCheckResult>("DeviceCheckResult"); }

    // 32-bit, 16-bit and 1-bit displays, and the four screens of the fixture: the frame is the export test's, pixel for pixel.
    void argb8888_data() { screens(); }
    void argb8888() { QFETCH(QString, screen); QFETCH(QString, raw); frameMatchesHarness(DEVCHECK_ARGB_DIR, screen, raw); }
    void rgb565_data() { screens(); }
    void rgb565() { QFETCH(QString, screen); QFETCH(QString, raw); frameMatchesHarness(DEVCHECK_RGB565_DIR, screen, raw); }
    void mono1_data() { screens(); }
    void mono1() { QFETCH(QString, screen); QFETCH(QString, raw); frameMatchesHarness(DEVCHECK_MONO1_DIR, screen, raw); }

    // A second run of the same screen doesn't export or build: the cache answers.
    void aSecondRunHitsTheCache()
    {
        const Toolchain tc = Toolchain::find();
        if (!tc.ok()) QSKIP(qPrintable("No C compiler: " + tc.problem));
        Project project;
        QString error;
        QVERIFY2(project.load(QString(DEVCHECK_RGB565_DIR) + "/fixture.mguiproj", &error), qPrintable(error));
        QTemporaryDir cache;
        DeviceCheck dc;
        dc.setCacheDir(cache.path());
        const DeviceCheckRequest request = DeviceCheckRequest::of(project, {}, "main.xml");
        const DeviceCheckResult first = run(dc, request);
        QVERIFY2(first.ok(), qPrintable(first.message));
        QVERIFY(!first.fromCache);
        const QString key = dc.lastKey();
        QElapsedTimer t;
        t.start();
        const DeviceCheckResult second = run(dc, request);
        QVERIFY2(second.ok(), qPrintable(second.message));
        QVERIFY(second.fromCache);
        QCOMPARE(dc.lastKey(), key);
        QVERIFY2(t.elapsed() < 1000, qPrintable(QString("the cached run took %1 ms").arg(t.elapsed())));
        QCOMPARE(FrameDiff::compare(first.frame, second.frame).different, 0);

        // Another screen is another key.
        const DeviceCheckResult other = run(dc, DeviceCheckRequest::of(project, {}, "layout.xml"));
        QVERIFY2(other.ok(), qPrintable(other.message));
        QVERIFY(!other.fromCache);
        QVERIFY(dc.lastKey() != key);
    }

    // The compiler's own message comes back, and the window gets a result and not a hang.
    void aFailedBuildIsReportedWithTheCompilersMessage()
    {
        const Toolchain tc = Toolchain::find();
        if (!tc.ok()) QSKIP(qPrintable("No C compiler: " + tc.problem));
        QTemporaryDir root;
        QVERIFY(QDir().mkpath(root.filePath("src/widgets")));
        QVERIFY(QDir().mkpath(root.filePath("include/mgui")));
        QFile bad(root.filePath("src/broken.c"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("int broken( { return ; }\n");
        bad.close();
        Project project;
        QString error;
        QVERIFY2(project.load(QString(DEVCHECK_RGB565_DIR) + "/fixture.mguiproj", &error), qPrintable(error));
        QTemporaryDir cache;
        DeviceCheck dc;
        dc.setCacheDir(cache.path());
        dc.setLibraryRoot(root.path());
        const DeviceCheckResult r = run(dc, DeviceCheckRequest::of(project, {}, "main.xml"));
        QCOMPARE(r.status, DeviceCheckResult::Status::BuildFailed);
        QVERIFY2(r.message.contains("broken.c"), qPrintable(r.message));
        QVERIFY2(r.message.contains("error", Qt::CaseInsensitive), qPrintable(r.message));
        QVERIFY(r.frame.isNull());
    }

    // An export that stops (here, an unknown screen) says so, and doesn't try to build.
    void anExportErrorStopsBeforeTheBuild()
    {
        const Toolchain tc = Toolchain::find();
        if (!tc.ok()) QSKIP(qPrintable("No C compiler: " + tc.problem));
        Project project;
        QString error;
        QVERIFY2(project.load(QString(DEVCHECK_RGB565_DIR) + "/fixture.mguiproj", &error), qPrintable(error));
        DeviceCheckRequest request = DeviceCheckRequest::of(project, {}, "main.xml");
        request.screens["main.xml"] = "<mgui><nonsense id='x'/></mgui>";
        QTemporaryDir cache;
        DeviceCheck dc;
        dc.setCacheDir(cache.path());
        const DeviceCheckResult r = run(dc, request);
        QCOMPARE(r.status, DeviceCheckResult::Status::ExportFailed);
        QVERIFY2(r.message.contains("nonsense"), qPrintable(r.message));
    }

    // With no compiler, the check says what is missing and how to set it. It never fails silently.
    void noCompilerSaysWhatToDo()
    {
        Toolchain none;
        none.problem = Toolchain::find("C:/definitely/not/here/cc.exe").problem;      // may be empty if another compiler exists
        if (none.problem.isEmpty()) none.problem = "Studio didn't find a C compiler. Choose one in Project Properties.";
        Project project;
        QString error;
        QVERIFY2(project.load(QString(DEVCHECK_RGB565_DIR) + "/fixture.mguiproj", &error), qPrintable(error));
        QTemporaryDir cache;
        DeviceCheck dc;
        dc.setCacheDir(cache.path());
        dc.setToolchain(none);
        const DeviceCheckResult r = run(dc, DeviceCheckRequest::of(project, {}, "main.xml"), 5000);
        QCOMPARE(r.status, DeviceCheckResult::Status::NoCompiler);
        QVERIFY2(r.message.contains("compiler"), qPrintable(r.message));
        QVERIFY(!dc.running());
    }

    // A path that you set wins over the search.
    void theCompilerSettingWins()
    {
        const Toolchain found = Toolchain::find();
        if (!found.ok()) QSKIP(qPrintable("No C compiler: " + found.problem));
        if (!QFileInfo(found.compiler).isAbsolute()) QSKIP("The compiler was found through vswhere, which has no path to set.");
        const Toolchain set = Toolchain::find(found.compiler);
        QCOMPARE(set.compiler, found.compiler);
        QVERIFY(set.description.contains("setting"));
    }

private:
    static void screens()
    {
        QTest::addColumn<QString>("screen");
        QTest::addColumn<QString>("raw");
        QTest::newRow("main") << "main.xml" << "frame.raw";
        QTest::newRow("settings, with an image") << "settings.xml" << "settings.raw";
        QTest::newRow("widgets, with tabs and a dialog") << "widgets.xml" << "widgets.raw";
        QTest::newRow("layout") << "layout.xml" << "layout.raw";
    }
};

QTEST_MAIN(DeviceCheckTest)
#include "test_devicecheck.moc"
