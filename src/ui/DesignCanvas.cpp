#include "ui/DesignCanvas.h"
#include <QSettings>

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>
#include <QWheelEvent>
#include <algorithm>

#include "core/Commands.h"
#include "core/Schema.h"
#include "render/Renderer.h"
#include "ui/Theme.h"

namespace {
const char *kMime = "application/x-mui-tag";
const int kZoomSteps[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
}

DesignCanvas::DesignCanvas(Session *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    m_snap = QSettings().value("canvas/snap", true).toBool();
    m_gridOn = QSettings().value("canvas/grid", false).toBool();
    m_rulers = QSettings().value("canvas/rulers", true).toBool();
    m_gridSize = std::clamp(QSettings().value("canvas/gridSize", 8).toInt(), 2, 128);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, [this] { if (m_dirty) renderNow(); });

    connect(session, &Session::changed, this, &DesignCanvas::scheduleRender);
    connect(&Renderer::instance(), &Renderer::assetsChanged, this, &DesignCanvas::scheduleRender);
    if (session->project()) {
        connect(session->project(), &Project::changed, this, &DesignCanvas::scheduleRender);
        connect(session->project(), &Project::opened, this, &DesignCanvas::scheduleRender);
    }
    connect(session, &Session::deviceChanged, this, [this] { updateGeometry(); resize(sizeHint()); });
    connect(session, &Session::selectionChanged, this, [this] { update(); });
    renderNow();
}

QSize DesignCanvas::sizeHint() const
{
    const DeviceSettings &d = m_session->doc()->device();
    return QSize(d.width * m_zoom + 2 * kMargin, d.height * m_zoom + 2 * kMargin);
}

QSize DesignCanvas::minimumSizeHint() const { return sizeHint(); }

void DesignCanvas::setZoom(int zoom)
{
    zoom = std::clamp(zoom, 1, 16);
    if (zoom == m_zoom) return;
    m_zoom = zoom;
    updateGeometry();
    update();
    emit zoomChanged(m_zoom);
}

int DesignCanvas::fitZoom(const QSize &viewport) const
{
    const DeviceSettings &d = m_session->doc()->device();
    int best = 1;
    for (int z : kZoomSteps)
        if (d.width * z + 2 * kMargin <= viewport.width() && d.height * z + 2 * kMargin <= viewport.height()) best = z;
    return best;
}

QPoint DesignCanvas::origin() const
{
    const DeviceSettings &d = m_session->doc()->device();
    return QPoint((width() - d.width * m_zoom) / 2, (height() - d.height * m_zoom) / 2);
}

QPoint DesignCanvas::toDevice(const QPoint &w) const
{
    const QPoint o = origin();
    auto fdiv = [this](int a) { return a >= 0 ? a / m_zoom : -((-a + m_zoom - 1) / m_zoom); };
    return QPoint(fdiv(w.x() - o.x()), fdiv(w.y() - o.y()));
}

QRect DesignCanvas::toWidget(const QRect &r) const
{
    const QPoint o = origin();
    return QRect(o.x() + r.x() * m_zoom, o.y() + r.y() * m_zoom, r.width() * m_zoom, r.height() * m_zoom);
}

QRect DesignCanvas::rectOf(const Node *node) const { return node ? m_render.rects.value(node->uid) : QRect(); }

// ------------------------------------------------------------------ rendering

void DesignCanvas::scheduleRender()
{
    m_dirty = true;
    m_timer.start();
}

void DesignCanvas::renderNow()
{
    m_dirty = false;
    Renderer::instance().setProject(m_session->project());
    m_render = Renderer::instance().render(*m_session->doc());
    update();
    emit rendered();
}

// ------------------------------------------------------------------ hit tests

Node *DesignCanvas::hitTestIn(Node *n, const QPoint &p) const
{
    if (!n->isElement()) return nullptr;
    if (n->attr("hidden") == QLatin1String("true")) return nullptr;
    // Only the selected page of a tab view is on show, so the others can't be hit.
    if (n->tag == QLatin1String("tab") && n->parent && n->parent->tag == QLatin1String("tabview")) {
        int shown = 0, index = 0;
        for (const Node *sib : n->parent->children) {
            if (sib == n) break;
            index += sib->tag == QLatin1String("tab");
        }
        shown = n->parent->attr("selected", "0").toInt();
        if (index != shown) return nullptr;
    }
    const QRect r = rectOf(n);
    for (int i = int(n->children.size()) - 1; i >= 0; --i)
        if (Node *hit = hitTestIn(n->children[i], p)) return hit;
    return r.contains(p) ? n : nullptr;
}

Node *DesignCanvas::hitTest(const QPoint &p) const { return hitTestIn(m_session->doc()->root(), p); }

Node *DesignCanvas::containerAt(const QPoint &p) const
{
    Node *n = hitTest(p);
    Document *doc = m_session->doc();
    while (n && n != doc->root()) {
        const TagDef *def = Schema::find(n->tag);
        if (def && def->container) return n;
        n = n->parent;
    }
    return doc->root();
}

QRect DesignCanvas::handleRect(const QRect &s, int h) const
{
    const int sz = 7;
    QPoint c;
    switch (h) {
    case TL: c = s.topLeft(); break;
    case T: c = QPoint(s.center().x(), s.top()); break;
    case TR: c = s.topRight() + QPoint(1, 0); break;
    case R: c = QPoint(s.right() + 1, s.center().y()); break;
    case BR: c = s.bottomRight() + QPoint(1, 1); break;
    case B: c = QPoint(s.center().x(), s.bottom() + 1); break;
    case BL: c = s.bottomLeft() + QPoint(0, 1); break;
    default: c = QPoint(s.left(), s.center().y()); break;
    }
    return QRect(c.x() - sz / 2, c.y() - sz / 2, sz, sz);
}

int DesignCanvas::handleAt(const QPoint &w) const
{
    Node *sel = m_session->selected();
    if (!sel || sel == m_session->doc()->root() || m_session->selection().size() > 1) return None;
    const QRect s = toWidget(rectOf(sel));
    for (int h = TL; h <= L; ++h)
        if (handleRect(s, h).adjusted(-2, -2, 2, 2).contains(w)) return h;
    return None;
}

// -------------------------------------------------------------------- painting

void DesignCanvas::paintEvent(QPaintEvent *)
{
    const ThemeColors &c = Theme::colors();
    QPainter p(this);
    p.fillRect(rect(), c.workspace);

    const DeviceSettings &d = m_session->doc()->device();
    const QRect dev(origin(), QSize(d.width * m_zoom, d.height * m_zoom));
    p.setPen(c.border);
    p.drawRect(dev.adjusted(-1, -1, 0, 0));
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(dev, m_render.image);
    if (m_gridOn) paintGrid(p);
    if (m_rulers) {
        paintUserGuides(p);
        paintRulers(p);
    }

    Document *doc = m_session->doc();
    Node *sel = m_session->selected();

    // A scroll view draws nothing of its own, so a faint dashed line shows where it is.
    std::function<void(Node *)> views = [&](Node *n) {
        if (n->isElement() && n->tag == QLatin1String("scrollview")) {
            QColor a = c.accent;
            a.setAlpha(90);
            p.setPen(QPen(a, 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(toWidget(rectOf(n)).adjusted(0, 0, -1, -1));
        }
        for (Node *k : n->children) views(k);
    };
    if (doc->root()) views(doc->root());

    // Where a drop will land.
    if (m_dropUid) {
        if (Node *n = doc->find(m_dropUid)) {
            QColor a = c.accent;
            a.setAlpha(40);
            const QRect r = toWidget(rectOf(n));
            p.fillRect(r, a);
            p.setPen(QPen(c.accent, 1, Qt::DashLine));
            p.drawRect(r.adjusted(0, 0, -1, -1));
        }
    }

    // Where a moved or dropped element would go in a row, column or grid.
    if (!m_marker.isNull()) p.fillRect(toWidget(m_marker), c.accent);

    // The element under the pointer.
    if (m_hoverUid && (!sel || sel->uid != m_hoverUid) && !m_drag.active) {
        if (Node *n = doc->find(m_hoverUid)) {
            QColor a = c.accent;
            a.setAlpha(150);
            p.setPen(a);
            p.drawRect(toWidget(rectOf(n)).adjusted(0, 0, -1, -1));
        }
    }

    // Several selected: each outlined, and one dashed box around all of them.
    if (m_session->selection().size() > 1) {
        QRect box;
        for (Node *n : m_session->selection()) {
            const QRect r = toWidget(rectOf(n));
            box = box.united(r);
            p.setPen(QPen(c.accent, n == sel ? 2 : 1));
            p.setBrush(Qt::NoBrush);
            p.drawRect(r.adjusted(0, 0, -1, -1));
        }
        p.setPen(QPen(c.accent, 1, Qt::DashLine));
        p.drawRect(box.adjusted(-2, -2, 1, 1));
        if (m_drag.active && !m_chip.isEmpty()) {
            QFont f = font();
            f.setPointSizeF(8.5);
            p.setFont(f);
            const QFontMetrics fm(f);
            const QRect chip(box.right() + 8, box.bottom() + 8, fm.horizontalAdvance(m_chip) + 14, fm.height() + 6);
            p.setPen(Qt::NoPen);
            p.setBrush(c.accent);
            p.drawRoundedRect(chip, 2, 2);
            p.setPen(c.accentText);
            p.drawText(chip, Qt::AlignCenter, m_chip);
        }
    }

    // The rubber band.
    if (m_band && m_bandMoved) {
        QColor a = c.accent;
        a.setAlpha(40);
        const QRect b = QRect(m_bandStart, m_bandNow).normalized();
        p.fillRect(b, a);
        p.setPen(QPen(c.accent, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(b.adjusted(0, 0, -1, -1));
    }

    // A group has no box, so a dashed line around a selected one shows where it is.
    for (Node *n : m_session->selection())
        if (n->isGroup()) {
            p.setPen(QPen(c.accent, 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(toWidget(rectOf(n)).adjusted(-1, -1, 0, 0));
        }

    // The selection, with handles.
    if (sel && m_session->selection().size() == 1) {
        const QRect s = toWidget(rectOf(sel));
        p.setPen(QPen(c.accent, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(s.adjusted(0, 0, -1, -1));
        if (sel != doc->root()) {
            for (int h = TL; h <= L; ++h) {
                const QRect hr = handleRect(s, h);
                p.setPen(c.accent);
                p.setBrush(c.editor);
                p.drawRect(hr.adjusted(0, 0, -1, -1));
            }
        }
        if (m_drag.active && !m_chip.isEmpty()) {
            QFont f = font();
            f.setPointSizeF(8.5);
            p.setFont(f);
            const QFontMetrics fm(f);
            const QRect chip(s.right() + 8, s.bottom() + 8, fm.horizontalAdvance(m_chip) + 14, fm.height() + 6);
            p.setPen(Qt::NoPen);
            p.setBrush(c.accent);
            p.drawRoundedRect(chip, 2, 2);
            p.setPen(c.accentText);
            p.drawText(chip, Qt::AlignCenter, m_chip);
        }
    }

    if (m_drag.active) paintGuides(p);

    // A badge on each element whose image or font isn't ready, with the reason as its tooltip.
    m_badges.clear();
    collectBadges(doc->root(), &m_badges);
    {
        QFont f = font();
        f.setPointSizeF(8);
        f.setBold(true);
        p.setFont(f);
        for (const Badge &b : m_badges) {
            p.setPen(Qt::NoPen);
            p.setBrush(b.failed ? QColor(0xC4, 0x3E, 0x3E) : c.accent);
            p.drawEllipse(b.rect);
            p.setPen(b.failed ? QColor(Qt::white) : c.accentText);
            p.drawText(b.rect, Qt::AlignCenter, b.mark);
        }
    }

    // A hint for an empty design.
    bool empty = true;
    for (const Node *n : doc->root()->children)
        if (n->isElement()) { empty = false; break; }
    if (empty) {
        const QString text = tr("Drag a control from the Toolbox\nonto the design surface");
        QFont f = font();
        f.setPointSizeF(10);
        p.setFont(f);
        const QRect box = QFontMetrics(f).boundingRect(QRect(0, 0, 400, 200), Qt::AlignCenter, text)
                              .adjusted(-18, -12, 18, 12);
        QRect pill = box;
        pill.moveCenter(dev.center());
        QColor bg = c.editor;
        bg.setAlpha(235);
        p.setPen(c.border);
        p.setBrush(bg);
        p.drawRoundedRect(pill, 3, 3);
        p.setPen(c.textDim);
        p.drawText(pill, Qt::AlignCenter, text);
    }
}

// -------------------------------------------------------------------- dragging

QString DesignCanvas::valueFor(const Node *n, const char *attr, int px, bool allowRound, bool *kept) const
{
    const QRect pr = n->parent ? rectOf(n->parent) : QRect();
    const bool horizontal = attr[0] == 'x' || attr[0] == 'w';
    const Arrange::Resolved r = Arrange::valueLike(n->attr(attr), px, horizontal ? pr.width() : pr.height(), allowRound);
    if (r.kept && kept) *kept = true;
    return r.value;
}

bool DesignCanvas::numericRel(const Node *n, int &x, int &y) const
{
    const QRect r = rectOf(n);
    const QRect pr = n->parent ? rectOf(n->parent) : QRect();
    x = r.x() - pr.x();
    y = r.y() - pr.y();
    return r.isValid();
}

int DesignCanvas::insertionIndex(const Node *container, const QPoint &dp, const Node *skip, QRect *marker) const
{
    const QRect cr = rectOf(container);
    const bool row = container->tag == QLatin1String("row");
    const bool column = container->tag == QLatin1String("column");
    struct Slot { int index; QRect rect; };
    QList<Slot> kids;
    for (int i = 0; i < container->children.size(); ++i) {
        const Node *c = container->children[i];
        if (c->isElement() && c != skip && rectOf(c).isValid()) kids.append({ i, rectOf(c) });
    }
    int before = -1;                    // position in `kids` of the child that the new one goes before
    for (int k = 0; k < kids.size(); ++k) {
        const QRect r = kids[k].rect;
        const bool past = row ? dp.x() < r.center().x() : column ? dp.y() < r.center().y()
                                                                   : (dp.y() < r.top() || (dp.y() <= r.bottom() && dp.x() < r.center().x()));
        if (past) { before = k; break; }
    }
    int index = int(container->children.size());
    if (before >= 0) index = kids[before].index;
    if (marker) {
        if (kids.isEmpty()) *marker = row ? QRect(cr.left() + 2, cr.top(), 2, cr.height()) : QRect(cr.left(), cr.top() + 2, cr.width(), 2);
        else if (before >= 0) {
            const QRect r = kids[before].rect;
            *marker = row ? QRect(r.left() - 3, cr.top(), 2, cr.height()) : column ? QRect(cr.left(), r.top() - 3, cr.width(), 2)
                                                                                    : QRect(r.left() - 3, r.top(), 2, r.height());
        } else {
            const QRect r = kids.last().rect;
            *marker = row ? QRect(r.right() + 2, cr.top(), 2, cr.height()) : column ? QRect(cr.left(), r.bottom() + 2, cr.width(), 2)
                                                                                    : QRect(r.right() + 2, r.top(), 2, r.height());
        }
    }
    return index;
}

void DesignCanvas::beginDrag(Node *node, int handle, const QPoint &press)
{
    int rx, ry;
    if (!numericRel(node, rx, ry)) return;
    m_drag = Drag();
    m_drag.active = true;
    m_drag.uid = node->uid;
    m_drag.handle = handle;
    m_drag.pressWidget = press;
    m_drag.reorder = handle == None && node->parent && Schema::placesChildren(node->parent->tag);
    const QRect r = rectOf(node);
    m_drag.startRel = QRect(rx, ry, r.width(), r.height());
    m_drag.startAbs = r;
    for (const char *k : { "x", "y", "w", "h" }) {
        const Attr *a = node->find(k);
        m_drag.original[k] = a ? std::optional<QString>(a->value) : std::nullopt;
    }
    // Several selected, and this one is among them: they all move.
    const QList<Node *> sel = m_session->selection();
    if (handle == None && sel.size() > 1 && sel.contains(node)) {
        m_drag.reorder = false;
        m_drag.collapse = true;
        for (Node *o : sel) {
            if (o == node || o == m_session->doc()->root()) continue;
            if (o->parent && Schema::placesChildren(o->parent->tag)) continue;
            int ox, oy;
            if (!numericRel(o, ox, oy)) continue;
            Drag::Member m;
            m.uid = o->uid;
            const QRect orr = rectOf(o);
            m.startRel = QRect(ox, oy, orr.width(), orr.height());
            for (const char *k : { "x", "y", "w", "h" }) {
                const Attr *a = o->find(k);
                m.original[k] = a ? std::optional<QString>(a->value) : std::nullopt;
            }
            m_drag.group << m;
            m_drag.startAbs = m_drag.startAbs.united(orr);
        }
    }
}

void DesignCanvas::updateDrag(const QPoint &wp)
{
    Document *doc = m_session->doc();
    Node *node = doc->find(m_drag.uid);
    if (!node) return;
    const QPoint delta = QPoint(int(std::lround(double(wp.x() - m_drag.pressWidget.x()) / m_zoom)),
                                int(std::lround(double(wp.y() - m_drag.pressWidget.y()) / m_zoom)));
    if (!m_drag.moved && delta.isNull()) return;
    if (m_drag.reorder) {
        // The layout decides the position, so the drag changes the order and nothing else.
        if (!m_drag.moved && delta.manhattanLength() < 4) return;
        m_drag.moved = true;
        m_drag.index = insertionIndex(node->parent, toDevice(wp), node, &m_marker);
        m_chip = tr("Place %1 here").arg(node->tag);
        update();
        return;
    }
    m_drag.moved = true;

    QRect r = m_drag.startRel;
    const int h = m_drag.handle;
    const bool placed = node->parent && Schema::placesChildren(node->parent->tag);
    const QRect pAbs = node->parent ? rectOf(node->parent) : QRect();
    const bool snap = m_snap && !(m_mods & Qt::AltModifier) && node->parent;
    Arrange::SnapTargets targets;
    if (snap) {
        for (const Node *s : node->parent->children)
            if (s->isElement() && !m_session->isSelected(s) && s != node && rectOf(s).isValid()) targets.siblings << rectOf(s);
        targets.parent = pAbs;
        targets.grid = m_gridOn ? m_gridSize : 0;
        if (m_rulers)
            for (const ScreenGuide &g : guides()) (g.vertical ? targets.xLines : targets.yLines) << g.pos;
    }
    const int threshold = Arrange::thresholdFor(m_zoom);
    QPoint eff = delta;
    m_guides.clear();
    m_gaps.clear();
    if (h == None) {
        // Shift keeps the axis that you moved the most along.
        if (m_mods & Qt::ShiftModifier) {
            if (std::abs(eff.x()) >= std::abs(eff.y())) eff.setY(0); else eff.setX(0);
        }
        if (snap && !placed) {
            const Arrange::SnapResult sr = Arrange::snapMove(m_drag.startAbs.translated(eff), targets, threshold);
            eff += sr.delta;
            m_guides = sr.guides;
        }
        r.translate(eff);
        if (!placed) m_gaps = Arrange::gaps(m_drag.startAbs.translated(eff), targets.siblings, pAbs);
    } else {
        if (h == TL || h == L || h == BL) r.setLeft(std::min(r.left() + delta.x(), r.right()));
        if (h == TR || h == R || h == BR) r.setRight(std::max(r.right() + delta.x(), r.left()));
        if (h == TL || h == T || h == TR) r.setTop(std::min(r.top() + delta.y(), r.bottom()));
        if (h == BL || h == B || h == BR) r.setBottom(std::max(r.bottom() + delta.y(), r.top()));
        if (snap) {
            int edges = 0;
            if (h == TL || h == L || h == BL) edges |= Arrange::EdgeLeft;
            if (h == TR || h == R || h == BR) edges |= Arrange::EdgeRight;
            if (h == TL || h == T || h == TR) edges |= Arrange::EdgeTop;
            if (h == BL || h == B || h == BR) edges |= Arrange::EdgeBottom;
            const QRect abs(r.x() + pAbs.x(), r.y() + pAbs.y(), r.width(), r.height());
            const Arrange::SnapResult sr = Arrange::snapResize(abs, edges, targets, threshold);
            r = QRect(sr.rect.x() - pAbs.x(), sr.rect.y() - pAbs.y(), std::max(sr.rect.width(), 1), std::max(sr.rect.height(), 1));
            m_guides = sr.guides;
            m_gaps = Arrange::gaps(QRect(r.x() + pAbs.x(), r.y() + pAbs.y(), r.width(), r.height()), targets.siblings, pAbs);
        }
    }
    auto put = [&](const char *k, int v) { doc->setAttr(node, k, valueFor(node, k, v, true)); };
    if (!placed) { put("x", r.x()); put("y", r.y()); }
    if (h != None) { put("w", r.width()); put("h", r.height()); }
    for (const Drag::Member &m : m_drag.group)
        if (Node *o = doc->find(m.uid)) {
            doc->setAttr(o, "x", valueFor(o, "x", m.startRel.x() + eff.x(), true));
            doc->setAttr(o, "y", valueFor(o, "y", m.startRel.y() + eff.y(), true));
        }
    if (h == None && m_session->selection().size() > 1)
        m_chip = tr("%1 elements   %2, %3").arg(m_session->selection().size()).arg(eff.x() > 0 ? "+" + QString::number(eff.x()) : QString::number(eff.x())).arg(eff.y() > 0 ? "+" + QString::number(eff.y()) : QString::number(eff.y()));
    else
    m_chip = h == None ? tr("x %1   y %2").arg(r.x()).arg(r.y())
                       : tr("%1 × %2").arg(r.width()).arg(r.height());
    renderNow();
}

void DesignCanvas::endDrag(bool commit)
{
    if (!m_drag.active) return;
    Document *doc = m_session->doc();
    Node *node = doc->find(m_drag.uid);
    const bool moved = m_drag.moved;
    if (m_drag.reorder) {
        m_guides.clear();
        m_gaps.clear();
        const int newIndex = m_drag.index;
        Node *parent = node ? node->parent : nullptr;
        const int old = node ? node->indexInParent() : -1;
        m_drag = Drag();
        m_chip.clear();
        m_marker = QRect();
        if (node && parent && moved && commit && newIndex >= 0) {
            const int target = newIndex > old ? newIndex - 1 : newIndex;
            if (target != old) Edit::move(doc, node, parent, target);
        }
        update();
        return;
    }
    const int handle = m_drag.handle;
    using Finals = QList<std::pair<QString, std::optional<QString>>>;
    QList<std::pair<Node *, Finals>> all;       // the primary, then the others that moved with it
    auto takeFinals = [&](Node *n, const QHash<QString, std::optional<QString>> &original) {
        Finals finals;
        for (const char *k : { "x", "y", "w", "h" }) {
            const Attr *a = n->find(k);
            finals.append({ k, a ? std::optional<QString>(a->value) : std::nullopt });
            // Put the original back, so the undo step records the real change.
            doc->setAttr(n, k, original[k]);
        }
        all.append({ n, finals });
    };
    if (node && moved) {
        takeFinals(node, m_drag.original);
        for (const Drag::Member &m : m_drag.group)
            if (Node *o = doc->find(m.uid)) takeFinals(o, m.original);
    }
    const bool collapse = m_drag.collapse && !moved && commit;
    m_drag = Drag();
    m_chip.clear();
    m_guides.clear();
    m_gaps.clear();
    if (collapse && node) m_session->select(node);
    if (node && moved && commit) {
        if (all.size() == 1) {
            Edit::setAttrs(doc, node, all[0].second, handle == None ? tr("Move %1").arg(node->tag) : tr("Resize %1").arg(node->tag));
        } else {
            doc->undo()->beginMacro(tr("Move %1 elements").arg(all.size()));
            for (const auto &one : all) Edit::setAttrs(doc, one.first, one.second, tr("Move %1").arg(one.first->tag));
            doc->undo()->endMacro();
        }
    } else if (moved) {
        scheduleRender();
    }
    update();
}

void DesignCanvas::nudge(int dx, int dy)
{
    if (m_dirty) renderNow();                  // a key that repeats must start from the last step, not from an old frame
    if (nudgeInLayout(dx, dy)) return;
    const QList<Node *> set = selectedElements(true);
    if (set.isEmpty()) return;
    Document *doc = m_session->doc();
    if (set.size() > 1) doc->undo()->beginMacro(tr("Move %1 elements").arg(set.size()));
    for (Node *n : set) {
        int x, y;
        if (!numericRel(n, x, y)) continue;
        bool kept = false;
        QList<std::pair<QString, std::optional<QString>>> ch;
        if (dx) ch.append({ "x", valueFor(n, "x", x + dx, false, &kept) });
        if (dy) ch.append({ "y", valueFor(n, "y", y + dy, false, &kept) });
        if (kept) emit notice(tr("%1 is placed in percent, and a step of this size is not a whole percent. Drag it, or type a percent.").arg(n->attr("id").isEmpty() ? n->tag : n->attr("id")));
        if (!ch.isEmpty()) Edit::setAttrs(doc, n, ch, tr("Move %1").arg(n->tag));
    }
    if (set.size() > 1) doc->undo()->endMacro();
}

// The arrows on children of a row, column, or grid. A row's children move along it with Left and Right, and a column's with Up and
// Down: one place in the order. A grid's children move one cell. Returns true if the selection is such children, even when nothing
// moves, so that the arrows never write x and y that the layout would ignore.
bool DesignCanvas::nudgeInLayout(int dx, int dy)
{
    const QList<Node *> set = selectedElements(false);
    if (set.isEmpty()) return false;
    bool anyPlaced = false, anyFree = false;
    for (Node *n : set) (n->parent && Schema::placesChildren(n->parent->tag) ? anyPlaced : anyFree) = true;
    if (!anyPlaced || anyFree) return false;                  // free elements in the set: the arrows move those
    Document *doc = m_session->doc();
    const int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
    QList<Node *> flex;
    bool gridMacro = false;
    for (Node *n : set) {
        if (!n->parent || !Schema::placesChildren(n->parent->tag)) continue;
        const QString tag = n->parent->tag;
        if (tag == QLatin1String("row")) { if (sx) flex << n; }
        else if (tag == QLatin1String("column")) { if (sy) flex << n; }
        else if (tag == QLatin1String("grid")) {
            auto track = [](const Node *g, const char *attr) { const QString v = g->attr(attr); return v.isEmpty() ? 0 : int(v.split(',').size()); };
            const int rows = track(n->parent, "rows"), cols = track(n->parent, "cols");       // 0 when the grid doesn't say
            const int row = std::clamp(n->attr("row").toInt() + sy, 0, rows > 0 ? rows - 1 : 255);
            const int col = std::clamp(n->attr("col").toInt() + sx, 0, cols > 0 ? cols - 1 : 255);
            if (row == n->attr("row").toInt() && col == n->attr("col").toInt() && n->has("row") && n->has("col")) continue;
            if (!gridMacro) { doc->undo()->beginMacro(tr("Move in the grid")); gridMacro = true; }
            Edit::setAttrs(doc, n, { { "row", QString::number(row) }, { "col", QString::number(col) } }, tr("Move in the grid"));
        }
    }
    if (gridMacro) doc->undo()->endMacro();
    if (!flex.isEmpty()) Edit::restackStep(doc, flex, (sx + sy) > 0 ? 1 : -1);
    return true;
}

// Ctrl and the arrows change the size by 1, or 10 with Shift: Right and Down grow it, and Left and Up shrink it. For a child of a
// grid they change how many cells it spans instead.
void DesignCanvas::resizeBy(int dx, int dy)
{
    if (m_dirty) renderNow();
    const QList<Node *> set = selectedElements(false);
    if (set.isEmpty()) return;
    Document *doc = m_session->doc();
    if (set.size() > 1) doc->undo()->beginMacro(tr("Resize %1 elements").arg(set.size()));
    for (Node *n : set) {
        if (n->parent && n->parent->tag == QLatin1String("grid")) {
            const int cs = std::clamp((n->has("col-span") ? n->attr("col-span").toInt() : 1) + ((dx > 0) - (dx < 0)), 1, 255);
            const int rs = std::clamp((n->has("row-span") ? n->attr("row-span").toInt() : 1) + ((dy > 0) - (dy < 0)), 1, 255);
            Edit::setAttrs(doc, n, { { "col-span", cs == 1 ? std::optional<QString>() : QString::number(cs) }, { "row-span", rs == 1 ? std::optional<QString>() : QString::number(rs) } }, tr("Change span"));
            continue;
        }
        const QRect r = rectOf(n);
        if (!r.isValid()) continue;
        bool kept = false;
        QList<std::pair<QString, std::optional<QString>>> ch;
        if (dx) ch.append({ "w", valueFor(n, "w", std::max(1, r.width() + dx), false, &kept) });
        if (dy) ch.append({ "h", valueFor(n, "h", std::max(1, r.height() + dy), false, &kept) });
        if (kept) emit notice(tr("%1 is sized in percent, and a step of this size is not a whole percent. Drag a handle, or type a percent.").arg(n->attr("id").isEmpty() ? n->tag : n->attr("id")));
        if (!ch.isEmpty()) Edit::setAttrs(doc, n, ch, tr("Resize %1").arg(n->tag));
    }
    if (set.size() > 1) doc->undo()->endMacro();
}

QList<Node *> DesignCanvas::selectedElements(bool free) const
{
    QList<Node *> out;
    for (Node *n : m_session->selection()) {
        if (n == m_session->doc()->root()) continue;
        if (free && n->parent && Schema::placesChildren(n->parent->tag)) continue;       // the layout places it
        out << n;
    }
    return out;
}

void DesignCanvas::demoDrag(const Node *node, int dx, int dy)
{
    if (!node) return;
    renderNow();
    const QPoint from = toWidget(rectOf(node)).center();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(from), mapToGlobal(QPointF(from)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    mousePressEvent(&press);
    for (const QPoint &to : { from + QPoint(2, 2), from + QPoint(dx * m_zoom, dy * m_zoom) }) {
        QMouseEvent move(QEvent::MouseMove, QPointF(to), mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        mouseMoveEvent(&move);
    }
    repaint();
}

// ------------------------------------------------------------ rulers and guides

void DesignCanvas::setRulersShown(bool on)
{
    if (on == m_rulers) return;
    m_rulers = on;
    update();
    emit rulersChanged();
}

QString DesignCanvas::screenKey() const
{
    const Project *project = m_session->project();
    const Document *doc = m_session->doc();
    if (!project || !project->isOpen() || !doc || doc->path().isEmpty()) return QString();
    const QString rel = project->relativeTo(doc->path());
    return project->screens.contains(rel) ? rel : QString();
}

QList<ScreenGuide> DesignCanvas::guides() const
{
    const QString key = screenKey();
    if (!key.isEmpty()) return m_session->project()->guides.value(key);
    return m_loose.value(m_session->doc());
}

void DesignCanvas::keepLooseGuides()
{
    const QList<ScreenGuide> g = m_loose.take(m_session->doc());
    if (!g.isEmpty() && !screenKey().isEmpty()) storeGuides(g, tr("Guides"));
}

void DesignCanvas::storeGuides(const QList<ScreenGuide> &g, const QString &text)
{
    const QString key = screenKey();
    if (key.isEmpty()) {
        m_loose[m_session->doc()] = g;
    } else {
        m_session->project()->edit(text, [&](Project &p) {
            if (g.isEmpty()) p.guides.remove(key);
            else p.guides[key] = g;
        });
    }
    update();
}

void DesignCanvas::clearGuides()
{
    if (!guides().isEmpty()) storeGuides({}, tr("Clear guides"));
}

QRect DesignCanvas::leftRuler() const
{
    const DeviceSettings &d = m_session->doc()->device();
    return QRect(origin().x() - kRuler, origin().y(), kRuler, d.height * m_zoom);
}

QRect DesignCanvas::topRuler() const
{
    const DeviceSettings &d = m_session->doc()->device();
    return QRect(origin().x(), origin().y() - kRuler, d.width * m_zoom, kRuler);
}

// The guide within 3 pixels of a place on the canvas, or -1.
int DesignCanvas::guideAt(const QPoint &w) const
{
    const DeviceSettings &d = m_session->doc()->device();
    const QPoint o = origin();
    const QList<ScreenGuide> list = guides();
    for (int i = int(list.size()) - 1; i >= 0; --i) {
        const ScreenGuide &g = list[i];
        if (g.vertical) {
            if (std::abs(w.x() - (o.x() + g.pos * m_zoom)) <= 3 && w.y() >= o.y() && w.y() <= o.y() + d.height * m_zoom) return i;
        } else if (std::abs(w.y() - (o.y() + g.pos * m_zoom)) <= 3 && w.x() >= o.x() && w.x() <= o.x() + d.width * m_zoom) {
            return i;
        }
    }
    return -1;
}

void DesignCanvas::updateGuideDrag(const QPoint &w)
{
    const QPoint o = origin();
    m_gd.pos = int(std::lround(double(m_gd.vertical ? w.x() - o.x() : w.y() - o.y()) / m_zoom));
    update();
}

void DesignCanvas::endGuideDrag(bool commit)
{
    if (!m_gd.active) return;
    const GuideDrag gd = m_gd;
    m_gd = GuideDrag();
    const DeviceSettings &d = m_session->doc()->device();
    const bool inside = gd.pos >= 0 && gd.pos <= (gd.vertical ? d.width : d.height);
    QList<ScreenGuide> list = guides();
    if (commit) {
        if (gd.index < 0 && inside) {
            list << ScreenGuide{ gd.vertical, gd.pos };
            storeGuides(list, tr("Add guide"));
        } else if (gd.index >= 0 && gd.index < list.size()) {
            // Dragging one off the screen, back onto a ruler, takes it away.
            if (!inside) list.removeAt(gd.index);
            else if (list[gd.index].pos != gd.pos) list[gd.index].pos = gd.pos;
            else { update(); return; }
            storeGuides(list, inside ? tr("Move guide") : tr("Remove guide"));
        }
    }
    update();
}

void DesignCanvas::paintUserGuides(QPainter &p)
{
    const DeviceSettings &d = m_session->doc()->device();
    const QPoint o = origin();
    const QColor c(0xE6, 0x4D, 0xAA);
    p.setPen(QPen(c, 1));
    QList<ScreenGuide> list = guides();
    if (m_gd.active) {
        if (m_gd.index >= 0 && m_gd.index < list.size()) list[m_gd.index].pos = m_gd.pos;
        else list << ScreenGuide{ m_gd.vertical, m_gd.pos };
    }
    for (const ScreenGuide &g : list) {
        if (g.vertical) p.drawLine(o.x() + g.pos * m_zoom, o.y() - kRuler, o.x() + g.pos * m_zoom, o.y() + d.height * m_zoom);
        else p.drawLine(o.x() - kRuler, o.y() + g.pos * m_zoom, o.x() + d.width * m_zoom, o.y() + g.pos * m_zoom);
    }
    if (m_gd.active) {
        QFont f = font();
        f.setPointSizeF(8.5);
        p.setFont(f);
        const QFontMetrics fm(f);
        const QString label = QStringLiteral("%1 %2").arg(m_gd.vertical ? "x" : "y").arg(m_gd.pos);
        const QPoint at = m_gd.vertical ? QPoint(o.x() + m_gd.pos * m_zoom + 8, o.y() + 8) : QPoint(o.x() + 8, o.y() + m_gd.pos * m_zoom + 8);
        const QRect chip(at, QSize(fm.horizontalAdvance(label) + 14, fm.height() + 6));
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawRoundedRect(chip, 2, 2);
        p.setPen(Qt::white);
        p.drawText(chip, Qt::AlignCenter, label);
    }
}

// Ticks every 10, 20, 50, 100, 200, or 500 pixels, whichever is the first that leaves 50 screen pixels between the numbers.
void DesignCanvas::paintRulers(QPainter &p)
{
    const ThemeColors &c = Theme::colors();
    const DeviceSettings &d = m_session->doc()->device();
    const QPoint o = origin();
    int step = 10;
    for (int s : { 10, 20, 50, 100, 200, 500, 1000 }) {
        step = s;
        if (s * m_zoom >= 50) break;
    }
    const QRect left = leftRuler(), top = topRuler();
    p.fillRect(left, c.editor);
    p.fillRect(top, c.editor);
    p.setPen(c.border);
    p.drawRect(left.adjusted(0, 0, -1, -1));
    p.drawRect(top.adjusted(0, 0, -1, -1));
    QFont f = font();
    f.setPointSizeF(7);
    p.setFont(f);
    p.setPen(c.textDim);
    const int minor = std::max(1, step / 5);
    for (int v = 0; v <= d.width; v += minor) {
        const int x = o.x() + v * m_zoom;
        const bool major = v % step == 0;
        if (!major && minor * m_zoom < 4) continue;
        p.drawLine(x, top.bottom() - (major ? 7 : 3), x, top.bottom());
        if (major) p.drawText(x + 2, top.top() + 8, QString::number(v));
    }
    for (int v = 0; v <= d.height; v += minor) {
        const int y = o.y() + v * m_zoom;
        const bool major = v % step == 0;
        if (!major && minor * m_zoom < 4) continue;
        p.drawLine(left.right() - (major ? 7 : 3), y, left.right(), y);
        if (major) {
            p.save();
            p.translate(left.left() + 8, y + 2);
            p.rotate(-90);
            p.drawText(QPoint(2, 0), QString::number(v));
            p.restore();
        }
    }
}

void DesignCanvas::setGridShown(bool on)
{
    if (on == m_gridOn) return;
    m_gridOn = on;
    update();
    emit gridChanged();
}

void DesignCanvas::setGridSize(int size)
{
    size = std::clamp(size, 2, 128);
    if (size == m_gridSize) return;
    m_gridSize = size;
    update();
    emit gridChanged();
}

QPoint DesignCanvas::gridOrigin() const
{
    const Node *sel = m_session->selected();
    if (sel && sel->parent) return rectOf(sel->parent).topLeft();
    return QPoint(0, 0);
}

// A dot at every crossing of the grid. When the dots would be closer than 5 screen pixels they would only be noise, so the
// grid draws every second one, or every fourth, until they are not.
void DesignCanvas::paintGrid(QPainter &p)
{
    const DeviceSettings &d = m_session->doc()->device();
    int step = m_gridSize;
    while (step * m_zoom < 5) step *= 2;
    const QPoint o = gridOrigin();
    QColor dot = Theme::colors().textDim;
    dot.setAlpha(120);
    p.setPen(dot);
    // The first crossing at or after the left and top edge of the screen.
    const int x0 = o.x() % step, y0 = o.y() % step;
    for (int y = y0; y <= d.height; y += step)
        for (int x = x0; x <= d.width; x += step) {
            const QPoint w = origin() + QPoint(x * m_zoom, y * m_zoom);
            p.drawPoint(w);
        }
}

void DesignCanvas::setSnapEnabled(bool on)
{
    if (on == m_snap) return;
    m_snap = on;
    emit snapChanged(on);
}

// The lines that a snap used, and the distance to the neighbors. They are drawn over the canvas and never in the render, so the
// export doesn't have them.
void DesignCanvas::paintGuides(QPainter &p)
{
    const ThemeColors &c = Theme::colors();
    const QPoint o = origin();
    auto wx = [&](double x) { return o.x() + x * m_zoom; };
    auto wy = [&](double y) { return o.y() + y * m_zoom; };
    for (const Arrange::Guide &g : m_guides) {
        p.setPen(QPen(c.accent, 1, g.center ? Qt::DashLine : Qt::SolidLine));
        if (g.vertical) p.drawLine(QPointF(wx(g.pos), wy(g.from)), QPointF(wx(g.pos), wy(g.to)));
        else p.drawLine(QPointF(wx(g.from), wy(g.pos)), QPointF(wx(g.to), wy(g.pos)));
    }
    QFont f = font();
    f.setPointSizeF(8);
    p.setFont(f);
    const QFontMetrics fm(f);
    for (const Arrange::Gap &g : m_gaps) {
        const QPointF a(wx(g.from.x()), wy(g.from.y())), b(wx(g.to.x()), wy(g.to.y()));
        p.setPen(QPen(c.accent, 1));
        p.drawLine(a, b);
        // A small tick at each end, across the line.
        const QPointF t = g.horizontal ? QPointF(0, 3) : QPointF(3, 0);
        p.drawLine(a - t, a + t);
        p.drawLine(b - t, b + t);
        const QString label = QString::number(g.value);
        QRectF pill(0, 0, fm.horizontalAdvance(label) + 10, fm.height() + 2);
        pill.moveCenter((a + b) / 2);
        p.setPen(Qt::NoPen);
        p.setBrush(c.accent);
        p.drawRoundedRect(pill, 2, 2);
        p.setPen(c.accentText);
        p.drawText(pill, Qt::AlignCenter, label);
    }
}

void DesignCanvas::finishBand(bool commit)
{
    if (!m_band) return;
    const bool moved = m_bandMoved;
    const QRect band = QRect(toDevice(m_bandStart), toDevice(m_bandNow)).normalized();
    m_band = m_bandMoved = false;
    if (commit && moved) {
        QList<Node *> set = m_bandBase;
        for (Node *n : m_session->doc()->root()->children) {
            if (!n->isElement()) continue;
            const QRect r = rectOf(n);
            if (r.isValid() && r.intersects(band) && !set.contains(n)) set << n;
        }
        if (set.isEmpty()) m_session->select(m_session->doc()->root());
        else m_session->setSelection(set);
    }
    m_bandBase.clear();
    update();
}

// ---------------------------------------------------------------------- events

void DesignCanvas::updateCursor(const QPoint &w)
{
    if (m_rulers) {
        const int g = guideAt(w);
        if (g >= 0) { setCursor(guides().at(g).vertical ? Qt::SplitHCursor : Qt::SplitVCursor); return; }
        if (leftRuler().contains(w)) { setCursor(Qt::SplitHCursor); return; }
        if (topRuler().contains(w)) { setCursor(Qt::SplitVCursor); return; }
    }
    const int h = handleAt(w);
    switch (h) {
    case TL: case BR: setCursor(Qt::SizeFDiagCursor); break;
    case TR: case BL: setCursor(Qt::SizeBDiagCursor); break;
    case T: case B: setCursor(Qt::SizeVerCursor); break;
    case L: case R: setCursor(Qt::SizeHorCursor); break;
    default: setCursor(Qt::ArrowCursor);
    }
}

void DesignCanvas::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
    const int handle = e->button() == Qt::LeftButton ? handleAt(e->pos()) : None;
    if (handle != None) {
        beginDrag(m_session->selected(), handle, e->pos());
        return;
    }
    if (m_rulers && e->button() == Qt::LeftButton) {
        // A press on a ruler pulls out a new guide, and a press on a guide picks it up.
        const int hit = guideAt(e->pos());
        if (hit >= 0) {
            const ScreenGuide g = guides().at(hit);
            m_gd = { true, g.vertical, hit, g.pos };
            update();
            return;
        }
        if (leftRuler().contains(e->pos()) || topRuler().contains(e->pos())) {
            m_gd = { true, leftRuler().contains(e->pos()), -1, -1 };
            updateGuideDrag(e->pos());
            return;
        }
    }
    Node *hit = hitTest(toDevice(e->pos()));
    Node *root = m_session->doc()->root();
    const bool left = e->button() == Qt::LeftButton;
    const bool add = left && (e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
    const bool onElement = hit && hit != root;
    if (add && onElement) { m_session->toggle(hit); return; }          // Shift or Ctrl adds it, or takes it out
    if (onElement && m_session->isSelected(hit) && m_session->selection().size() > 1) {
        if (left) beginDrag(hit, None, e->pos());                      // the set stays, and moves together
        return;
    }
    if (!onElement) {
        // An empty place on the screen: the root, and a rubber band from here.
        if (!add) m_session->select(root);
        if (left) {
            m_band = true;
            m_bandMoved = false;
            m_bandStart = m_bandNow = e->pos();
            m_bandBase = add ? m_session->selection() : QList<Node *>();
        }
        return;
    }
    m_session->select(hit);
    if (left) beginDrag(hit, None, e->pos());
}

void DesignCanvas::mouseMoveEvent(QMouseEvent *e)
{
    const QPoint dp = toDevice(e->pos());
    const DeviceSettings &d = m_session->doc()->device();
    emit pointerMoved(dp, QRect(0, 0, d.width, d.height).contains(dp));
    m_mods = e->modifiers();
    if (m_gd.active) {
        updateGuideDrag(e->pos());
        return;
    }
    if (m_band) {
        m_bandNow = e->pos();
        if ((m_bandNow - m_bandStart).manhattanLength() >= 4) m_bandMoved = true;
        update();
        return;
    }
    if (m_drag.active) {
        updateDrag(e->pos());
        return;
    }
    Node *hit = hitTest(dp);
    const quint64 uid = hit && hit != m_session->doc()->root() ? hit->uid : 0;
    if (uid != m_hoverUid) { m_hoverUid = uid; update(); }
    updateCursor(e->pos());
}

void DesignCanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_gd.active) {
        endGuideDrag(true);
        return;
    }
    if (e->button() == Qt::LeftButton) {
        finishBand(true);
        endDrag(true);
    }
}

void DesignCanvas::leaveEvent(QEvent *)
{
    m_hoverUid = 0;
    emit pointerMoved(QPoint(), false);
    update();
}

void DesignCanvas::keyPressEvent(QKeyEvent *e)
{
    const int step = e->modifiers() & Qt::ShiftModifier ? 10 : 1;
    const bool resize = e->modifiers() & Qt::ControlModifier;
    switch (e->key()) {
    case Qt::Key_Left: resize ? resizeBy(-step, 0) : nudge(-step, 0); break;
    case Qt::Key_Right: resize ? resizeBy(step, 0) : nudge(step, 0); break;
    case Qt::Key_Up: resize ? resizeBy(0, -step) : nudge(0, -step); break;
    case Qt::Key_Down: resize ? resizeBy(0, step) : nudge(0, step); break;
    case Qt::Key_Escape:
        if (m_gd.active) {
            endGuideDrag(false);
        } else if (m_band) {
            finishBand(false);
        } else if (m_drag.active) {
            // Cancel: put everything back as it was.
            m_marker = QRect();
            Node *n = m_session->doc()->find(m_drag.uid);
            if (n) for (const char *k : { "x", "y", "w", "h" }) m_session->doc()->setAttr(n, k, m_drag.original[k]);
            for (const Drag::Member &m : m_drag.group)
                if (Node *o = m_session->doc()->find(m.uid))
                    for (const char *k : { "x", "y", "w", "h" }) m_session->doc()->setAttr(o, k, m.original[k]);
            m_drag = Drag();
            m_chip.clear();
            m_guides.clear();
            m_gaps.clear();
            scheduleRender();
        } else {
            m_session->select(nullptr);
        }
        break;
    default: QWidget::keyPressEvent(e);
    }
}

void DesignCanvas::wheelEvent(QWheelEvent *e)
{
    if (!(e->modifiers() & Qt::ControlModifier)) { e->ignore(); return; }
    int idx = 0;
    for (int i = 0; i < int(std::size(kZoomSteps)); ++i)
        if (kZoomSteps[i] <= m_zoom) idx = i;
    idx = std::clamp(idx + (e->angleDelta().y() > 0 ? 1 : -1), 0, int(std::size(kZoomSteps)) - 1);
    setZoom(kZoomSteps[idx]);
}

void DesignCanvas::contextMenuEvent(QContextMenuEvent *e)
{
    Node *hit = hitTest(toDevice(e->pos()));
    if (hit && !m_session->isSelected(hit)) m_session->select(hit);
    emit contextMenuWanted(e->globalPos());
}

// ----------------------------------------------------------------------- drops

void DesignCanvas::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasFormat(kMime)) e->acceptProposedAction();
}

void DesignCanvas::dragMoveEvent(QDragMoveEvent *e)
{
    if (!e->mimeData()->hasFormat(kMime)) return;
    e->acceptProposedAction();
    Node *c = containerAt(toDevice(e->position().toPoint()));
    const QPoint dp = toDevice(e->position().toPoint());
    const quint64 uid = c ? c->uid : 0;
    m_marker = QRect();
    if (c && Schema::placesChildren(c->tag)) insertionIndex(c, dp, nullptr, &m_marker);
    if (uid != m_dropUid) m_dropUid = uid;
    update();
}

void DesignCanvas::dragLeaveEvent(QDragLeaveEvent *)
{
    m_dropUid = 0;
    m_marker = QRect();
    update();
}

void DesignCanvas::dropEvent(QDropEvent *e)
{
    m_marker = QRect();
    m_dropUid = 0;
    if (!e->mimeData()->hasFormat(kMime)) return;
    const QString tag = QString::fromUtf8(e->mimeData()->data(kMime));
    const QPoint dp = toDevice(e->position().toPoint());
    Node *container = containerAt(dp);
    const QRect cr = rectOf(container);
    const QPoint pos(std::max(0, dp.x() - cr.x()), std::max(0, dp.y() - cr.y()));
    const int at = Schema::placesChildren(container->tag) ? insertionIndex(container, dp, nullptr, nullptr) : -1;
    Node *n = Edit::add(m_session->doc(), container, tag, pos, at);
    e->acceptProposedAction();
    if (n) m_session->select(n);
    setFocus();
}

// -------------------------------------------------------------------- badges

void DesignCanvas::collectBadges(const Node *node, QList<Badge> *out) const
{
    if (!node->isElement()) return;
    auto note = [&](const QString &resource, bool isImage) {
        if (resource.isEmpty()) return;
        const Renderer::ResourceStatus st = Renderer::instance().status(resource);
        if (st.state == Renderer::ResourceStatus::Ready) return;
        // A font name that isn't a resource is not ours to judge.
        if (!isImage && st.state == Renderer::ResourceStatus::Unknown) return;
        Badge b;
        const QRect r = toWidget(rectOf(node));
        b.rect = QRect(r.right() - 14, r.top() + 2, 14, 14);
        b.failed = st.state != Renderer::ResourceStatus::Baking;
        b.mark = b.failed ? QStringLiteral("!") : QStringLiteral("…");
        b.tip = st.state == Renderer::ResourceStatus::Baking
                    ? tr("“%1” is baking, so the canvas draws a stand-in. It redraws when the baker finishes.").arg(resource)
                    : st.reason;
        // Two badges on one element sit side by side.
        for (const Badge &o : *out)
            if (o.rect == b.rect) b.rect.translate(-16, 0);
        out->append(b);
    };
    if (node->tag == QLatin1String("image")) note(node->attr(QStringLiteral("src")), true);
    note(node->attr(QStringLiteral("font")), false);
    for (const Node *c : node->children) collectBadges(c, out);
}

bool DesignCanvas::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip) {
        const auto *h = static_cast<QHelpEvent *>(e);
        for (const Badge &b : m_badges)
            if (b.rect.contains(h->pos())) {
                QToolTip::showText(h->globalPos(), b.tip, this, b.rect);
                return true;
            }
        QToolTip::hideText();
    }
    return QWidget::event(e);
}
