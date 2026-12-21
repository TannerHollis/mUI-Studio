// SPDX-License-Identifier: GPL-3.0-only
// Reads and writes the XML that the mUI runtime loads.
//
// The reader accepts what the device's parser accepts: attributes in single or
// double quotes, attributes without a value, CDATA, comments, and processing
// instructions. Unlike the device's parser, it keeps comments, so that saving a
// file never deletes something that the author wrote.
#pragma once

#include <QString>
#include <memory>

#include "core/Document.h"

// The result of reading a screen: the tree and the device, or the line of the first error.
struct XmlResult {
    std::unique_ptr<Node> root;
    DeviceSettings device;
    int errorLine = 0;                  // 0 when the file read fine
    QString error;
    bool ok() const { return errorLine == 0 && root; }
};

namespace XmlIO {

// Reads the text of a screen. Check `ok()` on the result before you use `root`.
XmlResult parse(const QString &xml);

// Writes the whole document, with the device settings first.
QString write(const Node *root, const DeviceSettings &device);

// Writes one element and what is inside it, with no device line. Used for the
// clipboard and for the transient copy that the renderer loads.
QString writeFragment(const Node *node, int indent = 0);

// Reads the file of a screen into `doc` and sets its path. Returns false, and says why in `error`, if it can't.
bool load(Document &doc, const QString &path, QString *error);
// Writes `doc` to `path` and marks it as saved. Returns false, and says why in `error`, if it can't.
bool save(Document &doc, const QString &path, QString *error);

}  // namespace XmlIO
