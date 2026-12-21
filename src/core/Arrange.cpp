// SPDX-License-Identifier: GPL-3.0-only
#include "core/Arrange.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Arrange {

namespace {

// A place to snap to on one axis. Positions are doubled, so that the center of an odd size is a whole number.
struct Line {
    int pos2 = 0;
    bool center = false;
    bool object = true;         // an element or the parent, and not the grid
    bool grid = false;
    bool userGuide = false;     // a line that you placed. It wins a tie.
    QRect source;               // the rectangle that it comes from, for the length of the guide
    bool hasSource = false;
};

int lo(const QRect &r, bool x) { return x ? r.left() : r.top(); }
int len(const QRect &r, bool x) { return x ? r.width() : r.height(); }
int hi(const QRect &r, bool x) { return lo(r, x) + len(r, x); }          // the edge after the last pixel

void addRect(QList<Line> &out, const QRect &r, bool x, bool centers)
{
    Line l;
    l.source = r;
    l.hasSource = true;
    l.pos2 = lo(r, x) * 2;
    out << l;
    l.pos2 = hi(r, x) * 2;
    out << l;
    if (centers) {
        l.pos2 = lo(r, x) + hi(r, x);
        l.center = true;
        out << l;
    }
}

QList<Line> targetsOn(const SnapTargets &t, bool x, bool centers)
{
    QList<Line> out;
    for (const QRect &s : t.siblings)
        addRect(out, s, x, centers);
    for (int line : x ? t.xLines : t.yLines) {
        Line l;
        l.pos2 = line * 2;
        l.userGuide = true;
        out << l;
    }
    if (!t.parent.isEmpty()) {
        addRect(out, t.parent, x, centers);
        if (t.padding > 0 && len(t.parent, x) > 2 * t.padding) {
            Line l;
            l.source = t.parent;
            l.hasSource = true;
            l.pos2 = (lo(t.parent, x) + t.padding) * 2;
            out << l;
            l.pos2 = (hi(t.parent, x) - t.padding) * 2;
            out << l;
        }
    }
    return out;
}

// The grid line nearest to `pos2` (doubled), counted from the parent's top left. It is empty when there is no grid.
bool gridLine(const SnapTargets &t, bool x, int pos2, Line *out)
{
    if (t.grid <= 0 || t.parent.isEmpty()) return false;
    const int origin = lo(t.parent, x);
    const int rel = pos2 / 2 - origin;                  // pos2 / 2 rounds toward zero, which is fine for a nearest line
    const int k = static_cast<int>(std::lround(double(rel) / t.grid));
    out->pos2 = (origin + k * t.grid) * 2;
    out->object = false;
    out->grid = true;
    out->hasSource = false;
    return true;
}

struct Pick {
    bool found = false;
    int delta2 = 0;             // the move that reaches the line, doubled
    Line line;
    bool ownCenter = false;
    int rank = 0;               // how much a tie prefers it: center to center, then edge to edge, then the rest, then the grid
};

// The nearest line to any of `own` (doubled positions, with a flag for the center) within `threshold`.
Pick nearest(const QList<std::pair<int, bool>> &own, const QList<Line> &lines, const SnapTargets &t, bool x, int threshold)
{
    Pick best;
    auto consider = [&](int mine2, bool mineCenter, const Line &l) {
        const int d2 = l.pos2 - mine2;
        if (std::abs(d2) > 2 * threshold) return;
        const int rank = !l.object ? 0 : l.userGuide ? 4 : (l.center && mineCenter) ? 3 : (!l.center && !mineCenter) ? 2 : 1;
        const bool better = !best.found || std::abs(d2) < std::abs(best.delta2) || (std::abs(d2) == std::abs(best.delta2) && rank > best.rank);
        if (!better) return;
        best.rank = rank;
        best.found = true;
        best.delta2 = d2;
        best.line = l;
        best.ownCenter = mineCenter;
    };
    for (const auto &o : own) {
        for (const Line &l : lines)
            consider(o.first, o.second, l);
        Line g;
        if (gridLine(t, x, o.first, &g) && !o.second) consider(o.first, o.second, g);
    }
    return best;
}

Guide makeGuide(const Pick &p, const QRect &after, bool x)
{
    Guide g;
    g.vertical = x;
    g.pos = p.line.pos2 / 2.0;
    g.center = p.line.center;
    g.grid = p.line.grid;
    int a = x ? after.top() : after.left(), b = x ? after.bottom() + 1 : after.right() + 1;
    if (p.line.hasSource) {
        a = std::min(a, lo(p.line.source, !x));
        b = std::max(b, hi(p.line.source, !x));
    }
    g.from = a;
    g.to = b;
    return g;
}

}  // namespace

int thresholdFor(int zoom, int screenPixels)
{
    zoom = std::max(zoom, 1);
    return std::max(1, (screenPixels + zoom - 1) / zoom);
}

SnapResult snapMove(const QRect &moving, const SnapTargets &targets, int threshold)
{
    SnapResult r;
    r.rect = moving;
    threshold = std::max(threshold, 0);
    Pick px, py;
    for (bool x : { true, false }) {
        const QList<std::pair<int, bool>> own = { { lo(moving, x) * 2, false }, { lo(moving, x) + hi(moving, x), true }, { hi(moving, x) * 2, false } };
        (x ? px : py) = nearest(own, targetsOn(targets, x, true), targets, x, threshold);
    }
    r.delta = QPoint(px.found ? px.delta2 / 2 : 0, py.found ? py.delta2 / 2 : 0);
    r.rect = moving.translated(r.delta);
    if (px.found) r.guides << makeGuide(px, r.rect, true);
    if (py.found) r.guides << makeGuide(py, r.rect, false);
    return r;
}

SnapResult snapResize(const QRect &rect, int edges, const SnapTargets &targets, int threshold)
{
    SnapResult r;
    r.rect = rect;
    threshold = std::max(threshold, 0);
    int l = rect.left(), t = rect.top(), rt = rect.left() + rect.width(), b = rect.top() + rect.height();
    for (bool x : { true, false }) {
        const int minBit = x ? EdgeLeft : EdgeTop, maxBit = x ? EdgeRight : EdgeBottom;
        for (int bit : { minBit, maxBit }) {
            if (!(edges & bit)) continue;
            int &edge = bit == minBit ? (x ? l : t) : (x ? rt : b);
            const Pick p = nearest({ { edge * 2, false } }, targetsOn(targets, x, false), targets, x, threshold);
            if (!p.found) continue;
            int snapped = edge + p.delta2 / 2;
            // An edge can't cross the one on the other side.
            if (bit == minBit) snapped = std::min(snapped, x ? rt : b);
            else snapped = std::max(snapped, x ? l : t);
            if (snapped == edge) continue;
            edge = snapped;
            r.rect = QRect(l, t, rt - l, b - t);
            r.guides << makeGuide(p, r.rect, x);
        }
    }
    r.rect = QRect(l, t, rt - l, b - t);
    r.delta = r.rect.topLeft() - rect.topLeft();
    return r;
}

namespace {
// Division that rounds down, also for a negative number.
int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}  // namespace

QList<QRect> align(const QList<QRect> &rects, AlignMode mode, const QRect &to)
{
    if (rects.isEmpty()) return rects;
    QRect box = to;
    if (box.isNull()) {
        box = rects.first();
        for (const QRect &r : rects) box = box.united(r);
    }
    const int l = box.left(), t = box.top(), r = box.left() + box.width(), b = box.top() + box.height();
    QList<QRect> out = rects;
    for (QRect &q : out) {
        switch (mode) {
        case AlignMode::Left: q.moveLeft(l); break;
        case AlignMode::Right: q.moveLeft(r - q.width()); break;
        case AlignMode::HCenter: q.moveLeft(floorDiv(l + r - q.width(), 2)); break;
        case AlignMode::Top: q.moveTop(t); break;
        case AlignMode::Bottom: q.moveTop(b - q.height()); break;
        case AlignMode::VCenter: q.moveTop(floorDiv(t + b - q.height(), 2)); break;
        }
    }
    return out;
}

QList<QRect> distribute(const QList<QRect> &rects, Axis axis)
{
    const int n = rects.size();
    if (n < 3) return rects;
    const bool x = axis == Axis::Horizontal;
    QList<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return lo(rects[a], x) < lo(rects[b], x); });
    int sum = 0;
    for (const QRect &r : rects) sum += len(r, x);
    int end = hi(rects[order.first()], x);
    for (int i : order) end = std::max(end, hi(rects[i], x));
    const int free = (end - lo(rects[order.first()], x)) - sum;
    QList<QRect> out = rects;
    int pos = lo(rects[order.first()], x);
    for (int k = 0; k < n; ++k) {
        QRect &q = out[order[k]];
        if (x) q.moveLeft(pos); else q.moveTop(pos);
        // The k-th gap takes its share of what is free, and the shares add up to all of it.
        const int gap = floorDiv(free * (k + 1), n - 1) - floorDiv(free * k, n - 1);
        pos += len(q, x) + gap;
    }
    return out;
}

QList<QRect> sameSize(const QList<QRect> &rects, SizeMode mode, int reference)
{
    if (reference < 0 || reference >= rects.size()) return rects;
    QList<QRect> out = rects;
    const QSize s = rects[reference].size();
    for (QRect &q : out) {
        if (mode != SizeMode::Height) q.setWidth(s.width());
        if (mode != SizeMode::Width) q.setHeight(s.height());
    }
    return out;
}

Resolved valueLike(const QString &current, int px, int parentDim, bool allowRound)
{
    Resolved out;
    const QString cur = current.trimmed();
    if (!cur.endsWith(QLatin1Char('%')) || parentDim <= 0) {
        out.value = QString::number(px);
        return out;
    }
    const int near = int(std::lround(double(px) * 100.0 / parentDim));
    for (int d : { 0, -1, 1 })
        if (int(int64_t(parentDim) * (near + d) / 100) == px) {
            out.value = QString::number(near + d) + QLatin1Char('%');
            return out;
        }
    if (allowRound) {
        out.value = QString::number(near) + QLatin1Char('%');
        out.rounded = true;
    } else {
        out.value = cur;
        out.kept = true;
    }
    return out;
}

QRect centerIn(const QRect &rect, const QRect &parent, bool horizontally, bool vertically)
{
    QRect out = rect;
    if (horizontally) out.moveLeft(parent.left() + floorDiv(parent.width() - rect.width(), 2));
    if (vertically) out.moveTop(parent.top() + floorDiv(parent.height() - rect.height(), 2));
    return out;
}

QRect fillParent(const QRect &rect, const QRect &parent, FillMode mode)
{
    QRect out = rect;
    if (mode != FillMode::Height) { out.moveLeft(parent.left()); out.setWidth(parent.width()); }
    if (mode != FillMode::Width) { out.moveTop(parent.top()); out.setHeight(parent.height()); }
    return out;
}

QList<QRect> setGaps(const QList<QRect> &rects, Axis axis, int gap)
{
    if (rects.size() < 2) return rects;
    const bool h = axis == Axis::Horizontal;
    QList<int> order;
    for (int i = 0; i < rects.size(); ++i) order << i;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return h ? rects[a].left() < rects[b].left() : rects[a].top() < rects[b].top(); });
    QList<QRect> out = rects;
    int next = (h ? rects[order[0]].left() : rects[order[0]].top()) + (h ? rects[order[0]].width() : rects[order[0]].height()) + gap;
    for (int k = 1; k < order.size(); ++k) {
        QRect &r = out[order[k]];
        if (h) { r.moveLeft(next); next += r.width() + gap; }
        else { r.moveTop(next); next += r.height() + gap; }
    }
    return out;
}

QPoint stepOffset(int k, int dx, int dy)
{
    return QPoint(k * dx, k * dy);
}

QList<Gap> gaps(const QRect &rect, const QList<QRect> &others, const QRect &parent)
{
    QList<Gap> out;
    const int l = rect.left(), t = rect.top(), r = rect.left() + rect.width(), b = rect.top() + rect.height();
    // One side. `edge` is where the rectangle ends on it, and `dir` is -1 for the left and top, 1 for the right and bottom.
    auto side = [&](bool x, int dir) {
        const int edge = dir < 0 ? (x ? l : t) : (x ? r : b);
        const int crossLo = x ? t : l, crossHi = x ? b : r;
        bool found = false;
        int from = 0, mid = (crossLo + crossHi) / 2;
        for (const QRect &o : others) {
            const int oLo = x ? o.top() : o.left(), oHi = oLo + (x ? o.height() : o.width());
            if (oHi <= crossLo || oLo >= crossHi) continue;             // no overlap across
            const int near = dir < 0 ? (x ? o.left() + o.width() : o.top() + o.height()) : (x ? o.left() : o.top());
            if (dir < 0 ? near > edge : near < edge) continue;           // not fully beyond this side
            if (!found || (dir < 0 ? near > from : near < from)) {
                found = true;
                from = near;
                mid = (std::max(oLo, crossLo) + std::min(oHi, crossHi)) / 2;
            }
        }
        if (!found && !parent.isEmpty()) {
            const int pe = dir < 0 ? (x ? parent.left() : parent.top()) : (x ? parent.left() + parent.width() : parent.top() + parent.height());
            if (dir < 0 ? pe <= edge : pe >= edge) { found = true; from = pe; }
        }
        if (!found) return;
        const int value = dir < 0 ? edge - from : from - edge;
        if (value <= 0) return;
        Gap g;
        g.horizontal = x;
        g.value = value;
        g.from = x ? QPoint(from, mid) : QPoint(mid, from);
        g.to = x ? QPoint(edge, mid) : QPoint(mid, edge);
        out << g;
    };
    side(true, -1);
    side(true, 1);
    side(false, -1);
    side(false, 1);
    return out;
}

QList<std::pair<int, int>> zSteps(const QList<bool> &selected, int dir)
{
    const int n = int(selected.size());
    QList<int> at(n);                           // which original sibling is at each place now
    QList<bool> sel = selected;
    for (int i = 0; i < n; ++i) at[i] = i;
    QList<std::pair<int, int>> out;
    auto swapAt = [&](int i, int j) {
        out.append({ at[i], at[j] });
        std::swap(at[i], at[j]);
        const bool s = sel[i];
        sel[i] = sel[j];
        sel[j] = s;
    };
    if (dir > 0) {
        for (int i = n - 2; i >= 0; --i)
            if (sel[i] && !sel[i + 1]) swapAt(i, i + 1);
    } else {
        for (int i = 1; i < n; ++i)
            if (sel[i] && !sel[i - 1]) swapAt(i, i - 1);
    }
    return out;
}

LayoutAvailable layoutAvailable(LayoutKind kind)
{
    LayoutAvailable a;
    if (kind == LayoutKind::None) return a;
    a.align = true;
    a.distributeHorizontally = kind == LayoutKind::Row;
    a.distributeVertically = kind == LayoutKind::Column;
    return a;
}

ContainerSetting flexAlign(LayoutKind kind, AlignMode mode)
{
    if (kind != LayoutKind::Row && kind != LayoutKind::Column) return {};
    const bool horizontal = mode == AlignMode::Left || mode == AlignMode::HCenter || mode == AlignMode::Right;
    const bool main = (kind == LayoutKind::Row) == horizontal;          // a row's main axis is horizontal
    const bool first = mode == AlignMode::Left || mode == AlignMode::Top;
    const bool last = mode == AlignMode::Right || mode == AlignMode::Bottom;
    return { main ? QStringLiteral("justify") : QStringLiteral("align"),
             first ? QStringLiteral("start") : last ? QStringLiteral("end") : QStringLiteral("center") };
}

ContainerSetting flexDistribute(LayoutKind kind, Axis axis)
{
    if (kind == LayoutKind::Row && axis == Axis::Horizontal) return { QStringLiteral("justify"), QStringLiteral("between") };
    if (kind == LayoutKind::Column && axis == Axis::Vertical) return { QStringLiteral("justify"), QStringLiteral("between") };
    return {};
}

QString gridCell(const QString &current, AlignMode mode)
{
    // The two axes of a cell value: 0 is the start (left or top), 1 the center, 2 the end.
    int h = 1, v = 1;
    if (current.contains(QLatin1String("left"))) h = 0;
    else if (current.contains(QLatin1String("right"))) h = 2;
    if (current.contains(QLatin1String("top"))) v = 0;
    else if (current.contains(QLatin1String("bottom"))) v = 2;
    switch (mode) {
    case AlignMode::Left: h = 0; break;
    case AlignMode::HCenter: h = 1; break;
    case AlignMode::Right: h = 2; break;
    case AlignMode::Top: v = 0; break;
    case AlignMode::VCenter: v = 1; break;
    case AlignMode::Bottom: v = 2; break;
    }
    static const char *const names[3][3] = { { "top-left", "left", "bottom-left" },
                                              { "top", "center", "bottom" },
                                              { "top-right", "right", "bottom-right" } };
    return QString::fromLatin1(names[h][v]);
}

Available available(int free, int total)
{
    Available a;
    a.align = free >= 1;
    a.distribute = free >= 3;
    a.sameSize = total >= 2;
    return a;
}

}  // namespace Arrange
