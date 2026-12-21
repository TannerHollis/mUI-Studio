// SPDX-License-Identifier: GPL-3.0-only
#include "ui/TitleBar.h"

#include "ui/ThemeManager.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPainter>
#include <QScreen>
#include <QTimer>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>

#include <dwmapi.h>
#include <shellapi.h>
#endif

namespace chrome {

namespace {

constexpr int kHeight = 34;
constexpr int kIcon = 16;
constexpr int kEdge = 5; // where the mouse resizes the window

[[maybe_unused]] bool nativeWindows() { return QGuiApplication::platformName() == "windows"; }

} // namespace

// --- Buttons -----------------------------------------------------------------------------------------------------------

CaptionButton::CaptionButton(Role role, QWidget* parent) : QAbstractButton(parent), m_role(role) {
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setFixedSize(sizeHint());
    const QString name = role == Role::Minimize ? tr("Minimize") : role == Role::Maximize ? tr("Maximize") : tr("Close");
    setAccessibleName(name);
    setToolTip(name);
}

void CaptionButton::setNative(bool hovered, bool pressed) {
    if (m_hovered == hovered && m_pressed == pressed) return;
    m_hovered = hovered;
    m_pressed = pressed;
    update();
}

void CaptionButton::paintEvent(QPaintEvent*) {
    const ThemeColors& t = Theme::colors();
    const bool over = underMouse() || m_hovered;
    const bool down = isDown() || m_pressed;
    QPainter p(this);
    QColor ink = window()->isActiveWindow() || over ? t.text : t.textDim;
    if (over) {
        const bool close = m_role == Role::Close;
        QColor back = close ? QColor("#c42b1c") : t.hover;
        if (down) back = back.darker(115);
        p.fillRect(rect().adjusted(0, 0, 0, -1), back); // the line under the bar stays
        if (close) ink = Qt::white;
    }
    p.setPen(QPen(ink, 1.0));
    const QRectF box(width() / 2 - 5 + 0.5, height() / 2 - 5 + 0.5, 9, 9);
    if (m_role == Role::Minimize) {
        p.drawLine(QPointF(box.left(), box.center().y()), QPointF(box.right(), box.center().y()));
    } else if (m_role == Role::Close) {
        p.setRenderHint(QPainter::Antialiasing);
        p.drawLine(box.topLeft(), box.bottomRight());
        p.drawLine(box.topRight(), box.bottomLeft());
    } else if (window()->isMaximized()) {
        p.drawRect(QRectF(box.left(), box.top() + 2, 7, 7));
        p.drawPolyline(QPolygonF{{box.left() + 2, box.top() + 2}, {box.left() + 2, box.top()}, box.topRight(),
                                 {box.right(), box.bottom() - 2}, {box.right() - 2, box.bottom() - 2}});
    } else {
        p.drawRect(box);
    }
}

// --- Bar ---------------------------------------------------------------------------------------------------------------

TitleBar::TitleBar(QWidget* window, Kind kind) : QWidget(window), m_close(new CaptionButton(CaptionButton::Role::Close, this)) {
    setFixedHeight(kHeight);
    auto* across = new QHBoxLayout(this);
    across->setContentsMargins(iconArea().right() + 5, 0, 0, 0);
    across->setSpacing(0);
    if (kind == Kind::Window) {
        m_menus = new QMenuBar;
        m_menus->setObjectName("titleMenus");
        m_menus->setNativeMenuBar(false);
        m_menus->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        across->addWidget(m_menus, 0, Qt::AlignVCenter);
    }
    across->addStretch(1);
    if (kind == Kind::Window) {
        m_minimize = new CaptionButton(CaptionButton::Role::Minimize, this);
        m_maximize = new CaptionButton(CaptionButton::Role::Maximize, this);
        for (auto* button : {m_minimize, m_maximize}) across->addWidget(button);
        connect(m_minimize, &QAbstractButton::clicked, window, &QWidget::showMinimized);
    }
    across->addWidget(m_close);
    connect(m_close, &QAbstractButton::clicked, window, &QWidget::close);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &TitleBar::refresh);
}

void TitleBar::refresh() {
    if (m_maximize) {
        m_maximize->setAccessibleName(window()->isMaximized() ? tr("Restore") : tr("Maximize"));
        m_maximize->setNative(false, false);
    }
    update();
    for (auto* button : {m_minimize, m_maximize, m_close}) if (button) button->update();
}

QRect TitleBar::iconArea() const { return {11, (kHeight - kIcon) / 2, kIcon, kIcon}; }

TitleBar::Part TitleBar::partAt(const QPoint& at) const {
    if (iconArea().adjusted(-4, -4, 4, 4).contains(at)) return Part::Icon;
    const QWidget* child = childAt(at);
    if (!child) return Part::Empty;
    if (child == m_menus) return m_menus->actionAt(m_menus->mapFrom(this, at)) ? Part::Control : Part::Empty;
    return Part::Control;
}

void TitleBar::paintEvent(QPaintEvent*) {
    const ThemeColors& t = Theme::colors();
    QPainter p(this);
    p.fillRect(rect(), t.window);
    p.fillRect(QRect(0, height() - 1, width(), 1), t.border);
    window()->windowIcon().paint(&p, iconArea());

    QString title = window()->windowTitle();
    title.replace("[*]", window()->isWindowModified() ? "*" : "");
    const bool dialog = !m_menus;
    const int from = dialog ? iconArea().right() + 9 : (m_menus->actions().isEmpty() ? iconArea().right() : m_menus->geometry().right()) + 14;
    const int to = (dialog ? m_close : m_minimize)->x() - 14;
    if (to <= from) return;
    title = p.fontMetrics().elidedText(title, Qt::ElideRight, to - from);
    const int wide = p.fontMetrics().horizontalAdvance(title);
    const int centered = (width() - wide) / 2;
    // In the middle of a window if there is room, and else in the middle of what the menus leave.
    const int x = dialog ? from : centered >= from && centered + wide <= to ? centered : from + (to - from - wide) / 2;
    p.setPen(window()->isActiveWindow() ? t.text : t.textDim);
    p.drawText(QRect(x, 0, wide + 2, height() - 1), Qt::AlignLeft | Qt::AlignVCenter, title);
}

// --- The window under the bar ----------------------------------------------------------------------------------------------

#ifdef Q_OS_WIN
namespace {

/// Qt counts on no frame around such a window. With these styles, Windows moves, resizes, snaps, and animates it as any other.
void keepNative(HWND handle, bool dialog) {
    const LONG_PTR style = GetWindowLongPtrW(handle, GWL_STYLE);
    const LONG_PTR wanted = WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | (dialog ? 0 : WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    SetWindowLongPtrW(handle, GWL_STYLE, (style & ~static_cast<LONG_PTR>(WS_POPUP)) | wanted);
    const MARGINS shadow{0, 0, 1, 0}; // only a window with some frame has one
    DwmExtendFrameIntoClientArea(handle, &shadow);
    SetWindowPos(handle, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

/// Answer what Windows asks about the frame of a window. `bar` may be null until the window is shown.
bool answer(const QWidget& w, TitleBar* bar, const MSG* m, qintptr* result) {
    auto* maximize = bar ? bar->maximizeButton() : nullptr;
    const bool blocked = QApplication::activeModalWidget() && QApplication::activeModalWidget() != &w;
    switch (m->message) {
        case WM_NCCALCSIZE: {
            if (!m->wParam) break;
            // The whole window is ours. A maximized one reaches past the screen, so it ends at the taskbar.
            RECT& area = reinterpret_cast<NCCALCSIZE_PARAMS*>(m->lParam)->rgrc[0];
            if (IsZoomed(m->hwnd)) {
                MONITORINFO screen{};
                screen.cbSize = sizeof screen;
                if (GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &screen)) {
                    area.left = std::max(area.left, screen.rcWork.left);
                    area.top = std::max(area.top, screen.rcWork.top);
                    area.right = std::min(area.right, screen.rcWork.right);
                    area.bottom = std::min(area.bottom, screen.rcWork.bottom);
                    // A taskbar that hides itself only comes back if the window leaves it an edge.
                    APPBARDATA taskbar{};
                    taskbar.cbSize = sizeof taskbar;
                    if (SHAppBarMessage(ABM_GETSTATE, &taskbar) & ABS_AUTOHIDE) --area.bottom;
                }
            }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            POINT native{GET_X_LPARAM(m->lParam), GET_Y_LPARAM(m->lParam)};
            ScreenToClient(m->hwnd, &native);
            const QPoint at = (QPointF(native.x, native.y) / w.devicePixelRatioF()).toPoint();
            const bool resizable = w.minimumSize() != w.maximumSize() && !IsZoomed(m->hwnd);
            if (resizable) {
                const bool left = at.x() < kEdge, right = at.x() >= w.width() - kEdge, top = at.y() < kEdge, bottom = at.y() >= w.height() - kEdge;
                if (left || right || top || bottom) {
                    *result = top ? (left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP) : bottom ? (left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM) : left ? HTLEFT : HTRIGHT;
                    return true;
                }
            }
            *result = HTCLIENT;
            const QPoint in_bar = bar ? bar->mapFrom(&w, at) : QPoint(-1, -1);
            if (bar && bar->rect().contains(in_bar)) {
                const auto part = bar->partAt(in_bar);
                if (maximize && maximize->geometry().contains(in_bar)) *result = HTMAXBUTTON; // Windows 11 offers its layouts there
                else if (part == TitleBar::Part::Icon) *result = HTSYSMENU;
                else if (part == TitleBar::Part::Empty) *result = HTCAPTION;
            }
            return true;
        }
        case WM_NCMOUSEMOVE: {
            if (!maximize) break;
            const bool over = m->wParam == HTMAXBUTTON && !blocked;
            maximize->setNative(over, over && maximize->nativePressed());
            TRACKMOUSEEVENT leave{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, m->hwnd, 0};
            TrackMouseEvent(&leave);
            break;
        }
        case WM_NCMOUSELEAVE:
        case WM_MOUSEMOVE:
            if (maximize) maximize->setNative(false, false);
            break;
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (!maximize || m->wParam != HTMAXBUTTON) break;
            if (!blocked) maximize->setNative(true, true);
            *result = 0;
            return true;
        case WM_NCLBUTTONUP:
            if (!maximize || m->wParam != HTMAXBUTTON) break;
            if (maximize->nativePressed()) {
                maximize->setNative(false, false);
                maximize->click();
            }
            *result = 0;
            return true;
        default: break;
    }
    return false;
}

} // namespace
#endif

// --- Window --------------------------------------------------------------------------------------------------------------

Window::Window(QWidget* parent) : QMainWindow(parent) {
#ifdef Q_OS_WIN
    if (nativeWindows()) setWindowFlag(Qt::FramelessWindowHint);
    m_bar = new TitleBar(this, TitleBar::Kind::Window);
    m_menus = m_bar->menus();
    setMenuWidget(m_bar);
    connect(m_bar->maximizeButton(), &QAbstractButton::clicked, this, [this] { setMaximized(!isMaximized()); });
#else
    m_menus = menuBar();
#endif
}

void Window::setMaximized(bool on) {
#ifdef Q_OS_WIN
    if (nativeWindows()) {
        m_maximizeWhenShown = on && !isVisible();
        if (isVisible()) ShowWindow(reinterpret_cast<HWND>(winId()), on ? SW_MAXIMIZE : SW_RESTORE);
        return;
    }
#endif
    setWindowState(on ? windowState() | Qt::WindowMaximized : windowState() & ~Qt::WindowMaximized);
}

// Behind what Qt saves for the normal place of a maximized window. Qt itself would take off a frame that this one doesn't have.
static const QByteArray kMaximized = "maximized";

QByteArray Window::savePlace() const {
#ifdef Q_OS_WIN
    if (nativeWindows() && m_normal.isValid() && (isMaximized() || isMinimized())) {
        QWidget normal;
        normal.setGeometry(m_normal);
        return isMaximized() ? normal.saveGeometry() + kMaximized : normal.saveGeometry();
    }
#endif
    return saveGeometry();
}

QRect Window::sanePlace(const QRect& wanted, const QList<QRect>& screens) {
    QRect area;
    for (const QRect& s : screens) area = area.isNull() ? s : area.united(s);
    if (area.isNull()) return wanted;
    const QRect first = screens.first();
    // The default is 80% of the first screen, and not under 1280x800 unless the screen is smaller.
    const QSize size(qMin(first.width(), qMax(1280, first.width() * 8 / 10)), qMin(first.height(), qMax(800, first.height() * 8 / 10)));
    const QRect fallback(QPoint(first.center().x() - size.width() / 2, first.center().y() - size.height() / 2), size);
    if (!wanted.isValid() || wanted.width() < kMinSize.width() || wanted.height() < kMinSize.height()) return fallback;
    // Bigger than every screen it is on, or with no part of its top edge on a screen, is no place to restore to.
    QRect best;
    for (const QRect& s : screens)
        if (s.intersected(wanted).width() * s.intersected(wanted).height() > best.width() * best.height()) best = s;
    const QRect shown = best.isNull() ? QRect() : best.intersected(wanted);
    if (shown.isEmpty() || wanted.width() > best.width() + 16 || wanted.height() > best.height() + 16) return fallback;
    const QRect title(wanted.left(), wanted.top(), wanted.width(), 40);
    if (!best.intersects(title)) return fallback;
    return wanted;
}

void Window::restorePlace(const QByteArray& saved) {
    if (!restoreGeometry(saved)) return;
    QList<QRect> screens;
    for (const QScreen* s : QGuiApplication::screens()) screens << s->availableGeometry();
    const QRect place = sanePlace(geometry(), screens);
    if (place != geometry()) {
        setWindowState(windowState() & ~Qt::WindowMaximized);
        setGeometry(place);
        return;
    }
    const bool maximized = isMaximized() || saved.endsWith(kMaximized);
    if (isMaximized()) setWindowState(windowState() & ~Qt::WindowMaximized);
    if (maximized) setMaximized(true);
}

bool Window::event(QEvent* event) {
    const bool done = QMainWindow::event(event);
    switch (event->type()) {
        case QEvent::WindowTitleChange:
        case QEvent::ModifiedChange:
        case QEvent::WindowIconChange:
        case QEvent::WindowActivate:
        case QEvent::WindowDeactivate:
        case QEvent::WindowStateChange:
            if (m_bar) m_bar->refresh();
            break;
#ifdef Q_OS_WIN
        case QEvent::Move:
        case QEvent::Resize:
            if (nativeWindows() && internalWinId()) {
                const HWND handle = reinterpret_cast<HWND>(internalWinId());
                // Not while the window is still being made, when it is smaller than any window should be.
                if (!IsZoomed(handle) && !IsIconic(handle) && width() >= kMinSize.width() && height() >= kMinSize.height()) m_normal = geometry();
            }
            break;
        case QEvent::Show:
            if (m_maximizeWhenShown) {
                // Windows has to show it first. Nobody needs to see that.
                m_maximizeWhenShown = false;
                const HWND handle = reinterpret_cast<HWND>(winId());
                const auto hide = [handle](BOOL on) { DwmSetWindowAttribute(handle, DWMWA_CLOAK, &on, sizeof on); };
                hide(TRUE);
                QTimer::singleShot(0, this, [this, hide] {
                    setMaximized(true);
                    hide(FALSE);
                });
            }
            break;
        case QEvent::WinIdChange:
            if (m_bar && nativeWindows() && internalWinId()) keepNative(reinterpret_cast<HWND>(internalWinId()), false);
            break;
#endif
        default: break;
    }
    return done;
}

bool Window::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
#ifdef Q_OS_WIN
    const MSG* m = static_cast<MSG*>(message);
    if (m_bar && nativeWindows() && internalWinId() && m->hwnd == reinterpret_cast<HWND>(internalWinId()) && answer(*this, m_bar, m, result)) return true;
#endif
    return QMainWindow::nativeEvent(type, message, result);
}

// --- Dialogs ---------------------------------------------------------------------------------------------------------------

#ifdef Q_OS_WIN
namespace {

void colorFrame(const QWidget* window) {
    if (!window->internalWinId()) return;
    const auto type = window->windowType();
    if (type != Qt::Window && type != Qt::Dialog && type != Qt::Tool) return;
    const ThemeColors& t = Theme::colors();
    const auto set = [&](DWORD attribute, const QColor& color) {
        const COLORREF value = RGB(color.red(), color.green(), color.blue());
        DwmSetWindowAttribute(reinterpret_cast<HWND>(window->internalWinId()), attribute, &value, sizeof value); // fails before Windows 11
    };
    set(DWMWA_BORDER_COLOR, t.border);
    set(DWMWA_CAPTION_COLOR, t.window);
    set(DWMWA_TEXT_COLOR, t.text);
}

TitleBar* barOf(const QWidget* dialog) { return dialog->findChild<TitleBar*>(QString(), Qt::FindDirectChildrenOnly); }

/// Watches every window of the program, because Qt makes some itself, such as message boxes.
const char* const kOurs = "ownTitleBar";      // a dialog whose frame we took

class Frames : public QObject, public QAbstractNativeEventFilter {
public:
    using QObject::QObject;

    bool eventFilter(QObject* object, QEvent* event) override {
        if (!object->isWidgetType()) return false;
        auto* w = static_cast<QWidget*>(object);
        if (!w->isWindow()) return false;
        const bool dialog = w->windowType() == Qt::Dialog;
        switch (event->type()) {
            case QEvent::WindowTitleChange:
                // Qt would show a message box as a task dialog of Windows, which has the frame of Windows.
                if (auto* box = qobject_cast<QMessageBox*>(w)) box->setOption(QMessageBox::Option::DontUseNativeDialog);
                // The first time, it has no window of Windows yet. It can only lose its frame then.
                if (dialog && nativeWindows() && !w->testAttribute(Qt::WA_WState_Created) && !w->windowFlags().testFlag(Qt::FramelessWindowHint)) {
                    w->setProperty(kOurs, true);
                    w->setWindowFlag(Qt::FramelessWindowHint);
                }
                [[fallthrough]];
            case QEvent::WindowActivate:
            case QEvent::WindowDeactivate:
                if (auto* bar = dialog ? barOf(w) : nullptr) bar->refresh();
                break;
            case QEvent::WinIdChange:
                if (dialog && ours(w) && w->internalWinId()) keepNative(reinterpret_cast<HWND>(w->internalWinId()), true);
                break;
            case QEvent::Polish: // before it gets its size
                if (dialog) addBar(w);
                break;
            case QEvent::Show:
                if (dialog) addBar(w);
                if (nativeWindows()) colorFrame(w);
                break;
            default: break;
        }
        return false;
    }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr* result) override {
        const MSG* m = static_cast<MSG*>(message);
        if (m->message != WM_NCCALCSIZE && m->message != WM_NCHITTEST) return false; // it has no button to maximize
        const QWidget* w = QWidget::find(reinterpret_cast<WId>(m->hwnd));
        return w && w->isWindow() && w->windowType() == Qt::Dialog && ours(w) && answer(*w, barOf(w), m, result);
    }

private:
    static bool ours(const QWidget* w) { return nativeWindows() && w->property(kOurs).toBool(); }

    static void addBar(QWidget* w) {
        // The dialogs for files belong to Windows.
        if (!w->layout() || w->layout()->menuBar() || w->testAttribute(Qt::WA_DontShowOnScreen) || (nativeWindows() && !ours(w))) return;
        w->layout()->setMenuBar(new TitleBar(w, TitleBar::Kind::Dialog));
        if (w->testAttribute(Qt::WA_Resized)) w->resize(w->width(), w->height() + kHeight); // it asked for that much below the bar
    }
};

} // namespace
#endif

void useOwnTitleBars() {
#ifdef Q_OS_WIN
    auto* frames = new Frames(qApp);
    qApp->installEventFilter(frames);
    if (!nativeWindows()) return;
    qApp->installNativeEventFilter(frames);
    QObject::connect(&ThemeManager::instance(), &ThemeManager::themeChanged, qApp, [] {
        for (const QWidget* w : QApplication::topLevelWidgets()) colorFrame(w);
    });
#endif
}

}  // namespace chrome
