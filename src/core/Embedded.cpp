// SPDX-License-Identifier: GPL-3.0-only
#include "core/Embedded.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

// Outside any namespace, as Q_INIT_RESOURCE needs. The resource is in a static library.
static void initEmbedded() { Q_INIT_RESOURCE(embedded); }

namespace Embedded {

QList<Document> legalDocuments()
{
    initEmbedded();
    const QString p = QStringLiteral(":/embedded/legal/");
    return {
        { QCoreApplication::translate("Embedded", "Notices and source code"), p + "THIRD-PARTY-NOTICES.txt" },
        { QCoreApplication::translate("Embedded", "mUI Studio: GNU GPL 3"), p + "GPL-3.0.txt" },
        { QCoreApplication::translate("Embedded", "mUI library: Apache 2.0"), p + "Apache-2.0.txt" },
        { QCoreApplication::translate("Embedded", "mUI library: notice"), p + "mUI-NOTICE.txt" },
        { QCoreApplication::translate("Embedded", "Qt: GNU LGPL 3"), p + "LGPL-3.0.txt" },
        { QCoreApplication::translate("Embedded", "Qt: parts from other authors"), p + "QT-THIRD-PARTY.txt" },
        { QCoreApplication::translate("Embedded", "libschrift: ISC"), p + "libschrift-ISC.txt" },
        { QCoreApplication::translate("Embedded", "LodePNG: zlib"), p + "lodepng-zlib.txt" },
        { QCoreApplication::translate("Embedded", "X.Org xcb libraries (Linux program): MIT/X11"), p + "xcb-MIT-X11.txt" },
        { QCoreApplication::translate("Embedded", "Ubuntu font: Ubuntu Font Licence 1.0"), p + "Ubuntu-Font-Licence-1.0.txt" },
    };
}

QString text(const QString &resourcePath)
{
    initEmbedded();
    QFile f(resourcePath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QString text = QString::fromUtf8(f.readAll());
    text.replace(QStringLiteral("@VERSION@"), QCoreApplication::applicationVersion());
    text.replace(QStringLiteral("@LIBRARY_TAG@"), QStringLiteral(STUDIO_MUI_TAG));
    return text;
}

QString saveExample(const QString &parentDir, QString *error)
{
    initEmbedded();
    const QDir parent(parentDir);
    if (!parent.exists()) {
        if (error) *error = QCoreApplication::translate("Embedded", "The folder %1 isn't there.").arg(QDir::toNativeSeparators(parentDir));
        return {};
    }
    QString name = QStringLiteral("thermostat");
    for (int n = 2; parent.exists(name); ++n) name = QStringLiteral("thermostat-%1").arg(n);
    const QString dir = parent.filePath(name);
    if (!QDir().mkpath(dir + QStringLiteral("/resources"))) {
        if (error) *error = QCoreApplication::translate("Embedded", "Couldn't make the folder %1.").arg(QDir::toNativeSeparators(dir));
        return {};
    }
    const QStringList files = { QStringLiteral("thermostat.muiproj"), QStringLiteral("resources/Ubuntu-Regular.ttf"),
                                QStringLiteral("resources/test_image.png") };
    for (const QString &f : files) {
        QFile in(QStringLiteral(":/embedded/example/") + f), out(dir + QLatin1Char('/') + f);
        if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) {
            if (error) *error = QCoreApplication::translate("Embedded", "Couldn't write %1.").arg(QDir::toNativeSeparators(out.fileName()));
            return {};
        }
        out.write(in.readAll());
    }
    return dir + QStringLiteral("/thermostat.muiproj");
}

}  // namespace Embedded
