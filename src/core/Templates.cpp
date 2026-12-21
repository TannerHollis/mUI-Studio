// SPDX-License-Identifier: GPL-3.0-only
#include "core/Templates.h"

#include <QFile>

// Outside any namespace, as Q_INIT_RESOURCE needs. The resource is in a static library.
static void initTemplates() { Q_INIT_RESOURCE(templates); }

QString tpl(const char *name)
{
    initTemplates();
    QFile f(QStringLiteral(":/templates/") + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly)) qFatal("no template %s", name);
    QString text = QString::fromUtf8(f.readAll());
    text.remove(QLatin1Char('\r'));
    return text.mid(text.indexOf(QLatin1Char('\n')) + 1);
}

QString withLicense(const QString &text)
{
    const QString line = QStringLiteral("/* SPDX-License-Identifier: Apache-2.0 */\n");
    return text.startsWith(line) ? text : line + text;
}
