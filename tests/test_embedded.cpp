// SPDX-License-Identifier: GPL-3.0-only
// What Studio carries inside its own file: the example project and the license texts.
#include <QtTest>

#include "core/Embedded.h"
#include "core/Project.h"

class EmbeddedTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QCoreApplication::setApplicationVersion(QStringLiteral("9.8.7")); }

    void everyLicenseTextIsThere()
    {
        const auto docs = Embedded::legalDocuments();
        QVERIFY(docs.size() >= 9);
        for (const auto &d : docs) {
            const QString t = Embedded::text(d.path);
            QVERIFY2(t.size() > 20, qPrintable(d.title));
            QVERIFY2(!t.contains(QLatin1String("@VERSION@")) && !t.contains(QLatin1String("@LIBRARY_TAG@")), qPrintable(d.title));
        }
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
};

QTEST_GUILESS_MAIN(EmbeddedTest)
#include "test_embedded.moc"
