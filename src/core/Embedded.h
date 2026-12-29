// SPDX-License-Identifier: GPL-3.0-only
// What Studio carries inside its own file: the example project and the license texts. The download is one program,
// so these can't be loose files beside it.
#pragma once
#include <QList>
#include <QString>

namespace Embedded {

struct Document {
    QString title;      // for the list in the Licenses window
    QString path;       // in the program's resources
};

// The notices and license texts, in the order that the Licenses window shows them.
QList<Document> legalDocuments();
QString text(const QString &resourcePath);

// Writes the thermostat example, with its font and image, into a new folder `name` inside `parentDir`. A name that is
// taken gets a number. Returns the path of the .muiproj, or an empty string and the reason in `error`.
QString saveExample(const QString &parentDir, QString *error);

}  // namespace Embedded
