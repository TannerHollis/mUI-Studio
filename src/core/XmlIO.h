// Reads and writes the XML that the mgui runtime loads.
//
// The reader accepts what the device's parser accepts: attributes in single or
// double quotes, attributes without a value, CDATA, comments, and processing
// instructions. Unlike the device's parser, it keeps comments, so that saving a
// file never deletes something that the author wrote.
#pragma once

#include <QString>
#include <memory>

#include "core/Document.h"

struct XmlResult {
    std::unique_ptr<Node> root;
    DeviceSettings device;
    int errorLine = 0;                  // 0 when the file read fine
    QString error;
    bool ok() const { return errorLine == 0 && root; }
};

namespace XmlIO {

XmlResult parse(const QString &xml);

// Writes the whole document, with the device settings first.
QString write(const Node *root, const DeviceSettings &device);

// Writes one element and what is inside it, with no device line. Used for the
// clipboard and for the transient copy that the renderer loads.
QString writeFragment(const Node *node, int indent = 0);

bool load(Document &doc, const QString &path, QString *error);
bool save(Document &doc, const QString &path, QString *error);

}  // namespace XmlIO
