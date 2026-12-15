#include "core/FrameDiff.h"

#include <algorithm>

namespace FrameDiff {

namespace {

int delta(QRgb a, QRgb b)
{
    return std::max({ qAbs(qRed(a) - qRed(b)), qAbs(qGreen(a) - qGreen(b)), qAbs(qBlue(a) - qBlue(b)) });
}

}  // namespace

Stats compare(const QImage &canvas, const QImage &device)
{
    Stats s;
    s.pixels = int(std::max(canvas.width() * canvas.height(), device.width() * device.height()));
    if (canvas.size() != device.size()) {
        s.sameSize = false;
        s.different = s.pixels;
        s.maxDelta = 255;
        return s;
    }
    const QImage a = canvas.convertToFormat(QImage::Format_ARGB32), b = device.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < a.height(); ++y) {
        const QRgb *ra = reinterpret_cast<const QRgb *>(a.constScanLine(y));
        const QRgb *rb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const int d = delta(ra[x], rb[x]);
            if (!d) continue;
            ++s.different;
            s.maxDelta = std::max(s.maxDelta, d);
            s.box = s.box.united(QRect(x, y, 1, 1));
        }
    }
    return s;
}

QImage map(const QImage &canvas, const QImage &device)
{
    const QImage b = device.convertToFormat(QImage::Format_ARGB32);
    QImage out(b.size(), QImage::Format_ARGB32);
    const bool same = canvas.size() == device.size();
    const QImage a = same ? canvas.convertToFormat(QImage::Format_ARGB32) : QImage();
    for (int y = 0; y < b.height(); ++y) {
        const QRgb *rb = reinterpret_cast<const QRgb *>(b.constScanLine(y));
        QRgb *ro = reinterpret_cast<QRgb *>(out.scanLine(y));
        const QRgb *ra = same ? reinterpret_cast<const QRgb *>(a.constScanLine(y)) : nullptr;
        for (int x = 0; x < b.width(); ++x) {
            const int d = ra ? delta(ra[x], rb[x]) : 255;
            if (d) {
                ro[x] = qRgb(std::min(255, 160 + d / 2), 40, 40);
            } else {
                const int g = (qRed(rb[x]) * 77 + qGreen(rb[x]) * 151 + qBlue(rb[x]) * 28) >> 8;
                ro[x] = qRgb(g / 4, g / 4, g / 4);
            }
        }
    }
    return out;
}

}  // namespace FrameDiff
