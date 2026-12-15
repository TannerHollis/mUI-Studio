// Compares two frames of the same screen, such as what the canvas draws and what a device draws, and makes a picture
// of where they differ. The functions keep no state, so any thread may call them.
#pragma once

#include <QImage>
#include <QRect>

namespace FrameDiff {

// How much two frames differ. A pixel differs if any of its color channels is not equal.
struct Stats {
    int pixels = 0;             // the number of pixels that were compared
    int different = 0;          // how many of them differ
    int maxDelta = 0;           // the largest difference of one channel, from 0 to 255
    QRect box;                  // the smallest rectangle that holds every pixel that differs
    bool sameSize = true;       // false if the frames have different sizes, and then every pixel counts as different
    // The share of the pixels that differ, in percent.
    double percent() const { return pixels ? 100.0 * different / pixels : 0.0; }
};

// Compares two frames. The alpha channel is ignored.
Stats compare(const QImage &canvas, const QImage &device);

// Draws the device frame dimmed, and every pixel that differs in red, brighter for a larger difference.
QImage map(const QImage &canvas, const QImage &device);

}  // namespace FrameDiff
