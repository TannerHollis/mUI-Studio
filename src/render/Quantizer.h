// Reduces a rendered frame to the color depth of the target display, so the
// canvas shows what the device would show.
#pragma once

#include <QImage>
#include <QString>

namespace Quantizer {

QStringList formats();                      // "rgb565", "rgb888", "argb8888", "gray8", "gray4", "mono1"
QString displayName(const QString &format); // "RGB565 (16-bit color)"
void apply(QImage &image, const QString &format);

}  // namespace Quantizer
