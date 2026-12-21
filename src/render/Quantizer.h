// SPDX-License-Identifier: GPL-3.0-only
// Reduces a rendered frame to the color depth of the target display, so the
// canvas shows what the device would show.
#pragma once

#include <QImage>
#include <QString>

namespace Quantizer {

// The display formats that Studio supports: "rgb565", "rgb888", "argb8888", "gray8", "gray4", and "mono1".
QStringList formats();
// The name for a menu, such as "RGB565 (16-bit color)".
QString displayName(const QString &format);
// Reduces `image` in place to the colors of `format`. Any thread may call it, on its own image.
void apply(QImage &image, const QString &format);

}  // namespace Quantizer
