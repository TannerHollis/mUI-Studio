// SPDX-License-Identifier: GPL-3.0-only
// The geometry of placing elements: where a moved or resized element snaps to, how a set of elements aligns and spreads out.
// It works on rectangles only, with no widgets and no document, so a test can run it without a window.
//
// A rectangle is in design pixels, as the XML has them: `x` and `y` are the top left, and the right edge is `x + w`.
#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <utility>

namespace Arrange {

// What an element can snap to, in the coordinates of one parent.
struct SnapTargets {
    QList<QRect> siblings;      // the other elements in the same parent, which stay where they are
    QRect parent;               // the parent's own rectangle. An empty one means that there is no parent to snap to.
    int padding = 0;            // the parent's padding. Its inner edges are targets too when this is above 0.
    int grid = 0;               // the grid size from the parent's top left. 0 means no grid.
    QList<int> xLines, yLines;  // guides that you put on the screen: a vertical line at each x, and a horizontal one at each y
};

// A line that a snap drew on, for the guides on the canvas.
struct Guide {
    bool vertical = true;       // a vertical line has an x, and a horizontal line has a y
    double pos = 0;             // a center of an odd size is half a pixel
    int from = 0, to = 0;       // the extent along the line, in the other axis
    bool center = false;        // the center of an element, and not an edge
    bool grid = false;
};

struct SnapResult {
    QRect rect;                 // the rectangle after snapping
    QPoint delta;               // how far the snap moved it
    QList<Guide> guides;
};

// The distance that a snap reaches, in design pixels, for a zoom factor. It is always `screenPixels` on the screen, which is why
// it gets smaller when you zoom in. It is never below 1.
int thresholdFor(int zoom, int screenPixels = 6);

// Moves `moving` so that its left, center, or right snaps to a line in x, and its top, middle, or bottom snaps to a line in y.
// A line is within `threshold` pixels. An element or the parent beats the grid. The nearest line wins.
SnapResult snapMove(const QRect &moving, const SnapTargets &targets, int threshold);

// Edges of a rectangle that a resize moves.
enum Edge { EdgeLeft = 1, EdgeTop = 2, EdgeRight = 4, EdgeBottom = 8 };

// Snaps only the edges in `edges`, and leaves the others where they are. A snapped edge can't cross the opposite one.
SnapResult snapResize(const QRect &rect, int edges, const SnapTargets &targets, int threshold);

// ---- the distances that a drag shows

// A distance between a rectangle and its nearest neighbor on one side, as a segment on the screen.
struct Gap {
    QPoint from, to;            // the segment, from the neighbor's edge to the rectangle's edge
    int value = 0;              // its length in pixels, always above 0
    bool horizontal = true;
};

// The gap on each of the four sides of `rect` to the nearest of `others` that lies fully beyond that side and overlaps it across
// the other axis. A side with none uses the edge of `parent` (when it isn't empty), measured at the middle of the rectangle.
// A side that touches has no gap.
QList<Gap> gaps(const QRect &rect, const QList<QRect> &others, const QRect &parent = QRect());

// ---- aligning a set

enum class AlignMode { Left, HCenter, Right, Top, VCenter, Bottom };

// Moves each rectangle so that it lines up with the others on one side or on a center. The set's own bounding box is the
// reference, or `to` when it is not empty, for example the parent of a single element. Sizes never change.
// The center of a size that doesn't fit is rounded down, so the rectangle sits half a pixel before the middle.
QList<QRect> align(const QList<QRect> &rects, AlignMode mode, const QRect &to = QRect());

enum class Axis { Horizontal, Vertical };

// Spaces three or more rectangles so that the gaps between them are equal. The one that is first along the axis and the one that
// is last stay where they are. A gap that doesn't divide evenly gives the extra pixels to the gaps one by one, so the gaps differ by
// 1 at most. The result is in the order of the input. Fewer than three come back unchanged.
QList<QRect> distribute(const QList<QRect> &rects, Axis axis);

enum class SizeMode { Width, Height, Both };

// Gives every rectangle the width, the height, or both of the one at `reference`. Positions (the top left) stay.
QList<QRect> sameSize(const QList<QRect> &rects, SizeMode mode, int reference = 0);

// ---- positions and sizes that are a percent

struct Resolved {
    QString value;              // what to write
    bool kept = false;          // the value could not be written, so `value` is the old one
    bool rounded = false;       // a percent that is nearest, and not exact
};

// The value to write for a position or a size of `px` pixels when the file now has `current`. A number stays a number. A percent
// (`50%`) stays a percent of `parentDim`, the way the runtime reads it: `parentDim * n / 100`, cut toward 0. If no whole percent gives
// exactly `px`, `allowRound` picks the nearest percent, and otherwise nothing changes (`kept`). A percent is never turned into pixels.
Resolved valueLike(const QString &current, int px, int parentDim, bool allowRound);

// ---- tools that use the parent

enum class FillMode { Width, Height, Both };

// Puts `rect` in the middle of `parent` on one axis or on both, and keeps its size. A size that doesn't divide leaves the extra pixel
// after it, so the rectangle sits half a pixel before the middle (the same rounding as Align).
QRect centerIn(const QRect &rect, const QRect &parent, bool horizontally, bool vertically);

// Gives `rect` the width, the height, or both of `parent`, and its left, its top, or both.
QRect fillParent(const QRect &rect, const QRect &parent, FillMode mode);

// Spaces a set one after another along an axis with `gap` pixels between each pair, in the order that they have now along it. The first
// stays where it is, and the others move along the axis only. Sizes never change, and the result is in the order of the input. Fewer
// than two come back unchanged. A gap below 0 is the overlap of that many pixels.
QList<QRect> setGaps(const QList<QRect> &rects, Axis axis, int gap);

// The copies that step-and-repeat makes: the offset of copy `k` (1 to `count`) is `k` steps of (dx, dy).
QPoint stepOffset(int k, int dx, int dy);

// ---- the order that elements are drawn in

// Moves the selected elements one place toward the front (`dir` is 1) or the back (-1) among their siblings. `selected` has a flag
// for each sibling, in drawing order (the last one is on top). The result is the swaps to make, in order: each pair is (the
// position of the one that moves, the position of the sibling that it passes), both as they were before the first swap. A selected
// run moves as one, and a selected element at the end of the order stays. Nothing moves when nothing is selected.
QList<std::pair<int, int>> zSteps(const QList<bool> &selected, int dir);


// A row, column, or grid places its children, so Align and Distribute can't move them. They change the container instead.
enum class LayoutKind { None, Row, Column, Grid };

struct LayoutAvailable {
    bool align = false;
    bool distributeHorizontally = false;     // only along the main axis of a container: a row's width, or a column's height
    bool distributeVertically = false;
};
LayoutAvailable layoutAvailable(LayoutKind kind);

// What an Align command writes on the container, as an attribute and a value, or an empty attribute when it writes none.
// A row lines its children up along it with `justify` (left, center, right) and across it with `align` (top, middle, bottom). A
// column does the opposite. Either way, the setting is the container's, so it applies to all of its children.
struct ContainerSetting {
    QString attr, value;
    bool isSet() const { return !attr.isEmpty(); }
};
ContainerSetting flexAlign(LayoutKind kind, AlignMode mode);
// Distribute along the main axis spreads the children over the container, with the space between them: `justify="between"`.
ContainerSetting flexDistribute(LayoutKind kind, Axis axis);

// The `cell` value of a grid child after an Align command, from its value now. An axis that isn't named keeps what it had, and a
// fill becomes a center on the other axis, because a cell that is not a fill uses the child's own size.
QString gridCell(const QString &current, AlignMode mode);

// ---- what the Arrange commands can do
// ---- children of a row, column, or grid for a selection

struct Available {
    bool align = false;         // one element aligns to its parent, and more align to each other
    bool distribute = false;    // needs three or more
    bool sameSize = false;      // needs two or more, and the primary is the model
};

// `free` is how many selected elements the document places by x and y. `total` is how many are selected, without the root.
// A child of a row, column, or grid is not free, because its container places it.
Available available(int free, int total);

}  // namespace Arrange
