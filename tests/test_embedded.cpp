// SPDX-License-Identifier: GPL-3.0-only
// What Studio carries inside its own file: the example project and the license texts.
#include <QtTest>
#include <QProcess>

#include "core/Embedded.h"
#include "core/Project.h"

class EmbeddedTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QCoreApplication::setApplicationVersion(QStringLiteral("9.8.7")); }

    void everyLicenseTextIsThere()
    {
        const auto docs = Embedded::legalDocuments();
        QVERIFY(docs.size() >= 10);
        for (const auto &d : docs) {
            const QString t = Embedded::text(d.path);
            QVERIFY2(t.size() > 20, qPrintable(d.title));
            QVERIFY2(!t.contains(QLatin1String("@VERSION@")) && !t.contains(QLatin1String("@LIBRARY_TAG@")), qPrintable(d.title));
        }
    }

    // Every file of packaging/licenses is in the program and in the list of Help > Licenses, so that a new license file
    // can't be forgotten.
    void everyLicenseFileIsEmbeddedAndListed()
    {
        const auto docs = Embedded::legalDocuments();
        QStringList listed;
        for (const auto &d : docs) listed << QFileInfo(d.path).fileName();
        const QDir dir(QStringLiteral(STUDIO_DIR "/packaging/licenses"));
        const QStringList files = dir.entryList(QDir::Files);
        QVERIFY(files.size() >= 9);
        for (const QString &f : files) {
            QVERIFY2(listed.contains(f), qPrintable(f + " is not in the list of licenses"));
            const QString t = Embedded::text(QStringLiteral(":/embedded/legal/") + f);
            QVERIFY2(t.size() > 20, qPrintable(f + " is not embedded"));
        }
        for (const QString &name : listed) QVERIFY2(name == QLatin1String("THIRD-PARTY-NOTICES.txt") || files.contains(name), qPrintable(name));
    }

    void theNoticesNameTheVersionAndTheSources()
    {
        const QString t = Embedded::text(Embedded::legalDocuments().first().path);
        QVERIFY(t.contains(QLatin1String("mUI Studio 9.8.7")));
        QVERIFY(t.contains(QLatin1String("/tree/v9.8.7")));
        QVERIFY(t.contains(QLatin1String("qtbase-everywhere-src-6.9.0.tar.xz")));
        QVERIFY(t.contains(QStringLiteral("/tree/") + QStringLiteral(STUDIO_MUI_TAG)));
    }

    void theExampleIsTheFileOnDisk()
    {
        QTemporaryDir dir;
        QString err;
        const QString path = Embedded::saveExample(dir.path(), &err);
        QVERIFY2(!path.isEmpty(), qPrintable(err));
        for (const QString f : { "thermostat.muiproj", "resources/Ubuntu-Regular.ttf", "resources/test_image.png" }) {
            QFile a(QStringLiteral(STUDIO_DIR "/examples/") + f), b(QFileInfo(path).absolutePath() + "/" + f);
            QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
            QCOMPARE(b.readAll(), a.readAll());
        }
        Project p;
        QVERIFY2(p.load(path, &err), qPrintable(err));
        QCOMPARE(p.name(), QStringLiteral("Thermostat"));
        QVERIFY(p.validate().isEmpty());
    }

    void aTakenNameGetsANumber()
    {
        QTemporaryDir dir;
        QString err;
        const QString first = Embedded::saveExample(dir.path(), &err), second = Embedded::saveExample(dir.path(), &err);
        QVERIFY(first.endsWith("/thermostat/thermostat.muiproj"));
        QVERIFY(second.endsWith("/thermostat-2/thermostat.muiproj"));
        QVERIFY(Embedded::saveExample(dir.path() + "/nowhere", &err).isEmpty());
        QVERIFY(!err.isEmpty());
    }

    // The baker is a part of this program: it starts itself with `--mui-bake`. The hook runs before main() when, and only when,
    // the first argument is exactly that, and the exit code and both streams are the baker's.
    static void self(const QStringList &args, QByteArray *out, QByteArray *err, int *code)
    {
        QProcess p;
        p.start(QCoreApplication::applicationFilePath(), args);
        const bool done = p.waitForFinished(30000);
        *out = p.readAllStandardOutput();
        *err = p.readAllStandardError();
        *code = done ? p.exitCode() : -1;
    }

    void theBakerRunsInsideThisProgram()
    {
        QTemporaryDir dir;
        QString e;
        const QString project = Embedded::saveExample(dir.path(), &e);
        QVERIFY2(!project.isEmpty(), qPrintable(e));
        const QString ttf = QFileInfo(project).path() + "/resources/Ubuntu-Regular.ttf";
        const QString outC = dir.filePath("f\u00F6nt \u65E5\u672C.c");        // a space and letters outside the Windows code page
        QByteArray out, err;
        int code = 0;
        self({ "--mui-bake", "font", ttf, "12", "4", "demo", outC }, &out, &err, &code);
        QVERIFY2(code == 0, err.constData());
        QVERIFY(QFileInfo(outC).size() > 1000);
        // A failure gives the exit code of the baker and its text on stderr, after the streams are flushed.
        self({ "--mui-bake", "font", dir.filePath("no such.ttf"), "12", "4", "demo", outC }, &out, &err, &code);
        QCOMPARE(code, 1);
        QVERIFY2(err.contains("cannot load font"), err.constData());
        self({ "--mui-bake" }, &out, &err, &code);
        QVERIFY(code != 0 && err.contains("usage:"));
    }

    void onlyTheExactFlagStartsTheBaker()
    {
        QByteArray out, err;
        int code = 0;
        for (const char *arg : { "--mui-bake2", "--mui-bak", "-mui-bake", "x--mui-bake" }) {
            self({ arg }, &out, &err, &code);
            QVERIFY2(!out.contains("usage:") && !err.contains("usage:") && !err.contains("mui_bake"), arg);
        }
    }
};

QTEST_GUILESS_MAIN(EmbeddedTest)
#include "test_embedded.moc"
