// SPDX-License-Identifier: GPL-3.0-only
#include "render/Quantizer.h"

#include <QObject>

namespace Quantizer {

QStringList formats() { return { "rgb565", "rgb888", "argb8888", "gray8", "gray4", "mono1" }; }

QString displayName(const QString &f)
{
    if (f == "rgb565") return QObject::tr("RGB565, 16-bit color");
    if (f == "rgb888") return QObject::tr("RGB888, 24-bit color");
    if (f == "argb8888") return QObject::tr("ARGB8888, 32-bit color");
    if (f == "gray8") return QObject::tr("Gray, 8-bit");
    if (f == "gray4") return QObject::tr("Gray, 4-bit");
    if (f == "mono1") return QObject::tr("Monochrome, 1-bit");
    return f;
}

static inline int expand(int v, int bits) { return (v << (8 - bits)) | (v >> (2 * bits - 8)); }

void apply(QImage &img, const QString &format)
{
    if (format == "rgb888" || format == "argb8888") return;
    for (int y = 0; y < img.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int r = qRed(row[x]), g = qGreen(row[x]), b = qBlue(row[x]);
            if (format == "rgb565") {
                row[x] = qRgb(expand(r >> 3, 5), expand(g >> 2, 6), expand(b >> 3, 5));
            } else {
                const int gray = (r * 77 + g * 151 + b * 28) >> 8;
                int v = gray;
                if (format == "gray4") v = (gray >> 4) * 17;
                else if (format == "mono1") v = gray >= 128 ? 255 : 0;
                row[x] = qRgb(v, v, v);
            }
        }
    }
}

}  // namespace Quantizer
