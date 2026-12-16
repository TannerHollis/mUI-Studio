// The design surface. It shows the frame that the real library drew, and lets
// you select, move and resize elements, and drop new ones from the toolbox.
#pragma once

#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <optional>

#include "core/Arrange.h"
#include "render/Renderer.h"
#include "core/Session.h"

// Create it and use it from the GUI thread only.
class QPainter;

class DesignCanvas : public QWidget {
    friend class WindowTest;               // tests/window drops tags onto it
    Q_OBJECT
public:
    explicit DesignCanvas(Session *session, QWidget *parent = nullptr);

    int zoom() const { return m_zoom; }
    void setZoom(int zoom);
    int fitZoom(const QSize &viewport) const;
    QRect rectOf(const Node *node) const;
    // Snapping: a moved or resized element jumps to the edges and centers of its siblings and its parent when it is near them.
    // Holding Alt while you drag turns it off for that drag. It is on at the start, and the choice is saved in the settings.
    bool snapEnabled() const { return m_snap; }
    void setSnapEnabled(bool on);
    // The grid: dots over the screen, and a snap target while it shows. Its lines count from the top left of the parent of the
    // selected element (the screen when nothing is selected). It is drawn over the canvas and is not in the export.
    bool gridShown() const { return m_gridOn; }
    int gridSize() const { return m_gridSize; }
    void setGridShown(bool on);
    void setGridSize(int size);
    // Rulers along the top and left of the screen, and the guides that you pull out of them. A guide is a line that elements snap to.
    // With a project open, the guides are saved in the project file. Without one, they last as long as the screen is open.
    bool rulersShown() const { return m_rulers; }
    void setRulersShown(bool on);
    QList<ScreenGuide> guides() const;
    void clearGuides();
    // Moves the guides of a screen that had no project into the project that now holds the screen.
    void keepLooseGuides();
    // Presses on an element and moves it by `dx` and `dy` design pixels, and leaves the button down, so that a picture can show the
    // guides. For pictures only: the next release drops it.
    void demoDrag(const Node *node, int dx, int dy);
    // The selected elements without the root, the primary first. With `free`, leave out the children of a row, column, or grid.
    // The value to write for `attr` (x, y, w, or h) of `n` when it is `px` pixels. A percent stays a percent of the parent. `kept` is set
    // when it could not be written exactly, and the old value comes back.
    // Draws the frame now if a change is waiting, so that `rectOf()` is current.
    void ensureRendered() { if (m_dirty) renderNow(); }
    QString valueFor(const Node *n, const char *attr, int px, bool allowRound, bool *kept = nullptr) const;
    QList<Node *> arrangeSet(bool free) const { return selectedElements(free); }
    const QStringList &problems() const { return m_render.problems; }

    // The size of the screen at the current zoom, with a margin.
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    // Something that the user should know, such as a value that couldn't be changed. For the status bar.
    void notice(const QString &text);
    // The rulers were shown or hidden.
    void rulersChanged();
    // The snapping was turned on or off.
    void snapChanged(bool on);
    // The grid was shown or hidden, or got another size.
    void gridChanged();
    // The scale changed.
    void zoomChanged(int zoom);
    // The pointer moved over the screen, to `device` in device pixels, or left it (`inside` is false).
    void pointerMoved(QPoint device, bool inside);
    // A new frame is ready, so the rectangles have changed.
    void rendered();
    // The user asked for the context menu at this place on the screen of the display.
    void contextMenuWanted(const QPoint &globalPos);

protected:
    // Qt calls these for the tooltip, painting, the mouse, the keyboard, and dragging. Each one is documented where it is
    // defined, in DesignCanvas.cpp.

    bool event(QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    // A mark on an element whose image or font is baking, failed, or isn't in the project.
    struct Badge {
        QRect rect;             // in widget coordinates
        QString mark;           // "…" or "!"
        QString tip;
        bool failed = false;
    };
    QList<Badge> m_badges;
    void collectBadges(const Node *node, QList<Badge> *out) const;

    enum Handle { None = -1, TL, T, TR, R, BR, B, BL, L };

    static constexpr int kMargin = 56;

    QPoint origin() const;                      // widget position of device pixel (0, 0)
    QPoint toDevice(const QPoint &w) const;
    QRect toWidget(const QRect &deviceRect) const;
    Node *hitTest(const QPoint &device) const;
    Node *hitTestIn(Node *n, const QPoint &device) const;
    Node *containerAt(const QPoint &device) const;
    int handleAt(const QPoint &w) const;
    QRect handleRect(const QRect &sel, int handle) const;
    void renderNow();
    void scheduleRender();
    void beginDrag(Node *node, int handle, const QPoint &pressWidget);
    void updateDrag(const QPoint &widgetPos);
    void endDrag(bool commit);
    void nudge(int dx, int dy);
    bool nudgeInLayout(int dx, int dy);
    void resizeBy(int dx, int dy);
    bool numericRel(const Node *n, int &x, int &y) const;
    void updateCursor(const QPoint &w);

    Session *m_session;
    RenderResult m_render;
    QTimer m_timer;
    bool m_dirty = true;
    int m_zoom = 2;

    QPointer<QWidget> m_unused;
    quint64 m_hoverUid = 0;
    quint64 m_dropUid = 0;
    QPoint m_dropPoint;

    struct Drag {
        bool active = false, moved = false;
        quint64 uid = 0;
        int handle = None;              // None means the whole element moves
        QPoint pressWidget;
        QRect startRel;                 // x, y relative to the parent; w, h
        QHash<QString, std::optional<QString>> original;
        bool reorder = false;           // a child of a row, column or grid moves in the order of its siblings
        int index = -1;                 // where it would go, as an index in the parent's children
        // The other selected elements that move with it. A child of a row, column or grid isn't one, because the layout places it.
        struct Member {
            quint64 uid = 0;
            QRect startRel;
            QHash<QString, std::optional<QString>> original;
        };
        QList<Member> group;
        QRect startAbs;                 // the whole set that moves, on the screen, before the drag
        bool collapse = false;          // a press on one of several, which selects only that one if it doesn't move
    } m_drag;
    // The rubber band from an empty place on the screen. The corners are in widget pixels.
    bool m_band = false, m_bandMoved = false;
    QPoint m_bandStart, m_bandNow;
    QList<Node *> m_bandBase;           // what stays selected when Shift or Ctrl is held
    void finishBand(bool commit);
    bool m_snap = true;
    bool m_gridOn = false;
    bool m_rulers = true;
    static constexpr int kRuler = 16;
    QString screenKey() const;           // the screen's path in the project, or empty
    void storeGuides(const QList<ScreenGuide> &g, const QString &text);
    QHash<const Document *, QList<ScreenGuide>> m_loose;
    // A guide that is being made or moved.
    struct GuideDrag {
        bool active = false, vertical = true;
        int index = -1;                 // in guides(), or -1 for a new one
        int pos = 0;
    } m_gd;
    int guideAt(const QPoint &w) const;
    QRect leftRuler() const, topRuler() const;
    void paintRulers(QPainter &p);
    void paintUserGuides(QPainter &p);
    void updateGuideDrag(const QPoint &w);
    void endGuideDrag(bool commit);
    int m_gridSize = 8;
    QPoint gridOrigin() const;           // in device pixels
    void paintGrid(QPainter &p);
    Qt::KeyboardModifiers m_mods;        // the keys of the last mouse event, for Alt and Shift while dragging
    QList<Arrange::Guide> m_guides;      // the lines that the last snap used, and the distances. They show while a drag lasts.
    QList<Arrange::Gap> m_gaps;
    void paintGuides(QPainter &p);
    // The elements that the arrows, align, and the like act on: the selection without the root, and without layout children
    // when `free` is set, because their layout places them.
    QList<Node *> selectedElements(bool free) const;
    // (Public, for the Arrange commands.)
    // Where an element would go among the children of a row, column or grid: an index in `container->children`.
    // `skip` is the element being moved. `marker` gets the line to draw, in device pixels.
    int insertionIndex(const Node *container, const QPoint &device, const Node *skip, QRect *marker) const;
    QRect m_marker;                     // the line that shows where a drop would land, in device pixels
    QString m_chip;
};
