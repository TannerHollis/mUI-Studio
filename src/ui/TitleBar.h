// SPDX-License-Identifier: GPL-3.0-only
// Title bars in the colors of the theme, with the menus of the main window in its bar. Windows still treats each
// window as an ordinary one, so it moves, resizes, snaps, maximizes, and has a shadow. Elsewhere than Windows, the
// windows keep their ordinary frames.
//
// Call useOwnTitleBars() once, before any window opens. It gives every dialog and message box such a bar.
#pragma once

#include <QAbstractButton>
#include <QList>
#include <QMainWindow>
#include <QRect>

class QMenuBar;

namespace chrome {

/// Minimize, maximize, or close.
class CaptionButton : public QAbstractButton {
    Q_OBJECT

public:
    enum class Role { Minimize, Maximize, Close };
    CaptionButton(Role role, QWidget* parent);

    /// Windows keeps the mouse over the maximize button to itself, so the window says where it is.
    void setNative(bool hovered, bool pressed);
    [[nodiscard]] bool nativePressed() const { return m_pressed; }
    [[nodiscard]] QSize sizeHint() const override { return {46, 34}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    Role m_role;
    bool m_hovered{false};
    bool m_pressed{false};
};

/// The icon, menus, title, and buttons at the top of a window, in the colors of the theme. That of a dialog has no menus, and only
/// a button to close it.
class TitleBar : public QWidget {
    Q_OBJECT

public:
    enum class Kind { Window, Dialog };
    TitleBar(QWidget* window, Kind kind);

    /// Null in a dialog, as is the button to maximize.
    [[nodiscard]] QMenuBar* menus() const { return m_menus; }
    [[nodiscard]] CaptionButton* maximizeButton() const { return m_maximize; }
    /// Draw it again, after the window has changed.
    void refresh();

    enum class Part { Control, Icon, Empty };
    /// What is at a point of the bar. The window can be moved by its empty parts.
    [[nodiscard]] Part partAt(const QPoint& at) const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    [[nodiscard]] QRect iconArea() const;
    QMenuBar* m_menus{nullptr};
    CaptionButton* m_minimize{nullptr};
    CaptionButton* m_maximize{nullptr};
    CaptionButton* m_close;
};

/// A window with that bar in place of the one from Windows, which still moves, resizes, snaps, and shadows it. Elsewhere, it
/// is an ordinary window.
class Window : public QMainWindow {
    Q_OBJECT

public:
    explicit Window(QWidget* parent = nullptr);

    /// Instead of menuBar(), which would put a second one in place of the title bar.
    [[nodiscard]] QMenuBar* menus() const { return m_menus; }
    [[nodiscard]] TitleBar* titleBar() const { return m_bar; }
    /// Instead of showMaximized() and showNormal(). Without a frame, Qt only gives the window the size of the screen, and Windows
    /// would not know that it is maximized.
    void setMaximized(bool on);
    /// Instead of saveGeometry() and restoreGeometry(), for the same reason.
    [[nodiscard]] QByteArray savePlace() const;
    /// Puts the window where `saved` says. A place that is smaller than kMinSize, larger than its screen, or off every screen is
    /// not used: the window is centered on the first screen instead, at 80% of it, and at least 1280x800 where the screen allows.
    void restorePlace(const QByteArray& saved);
    /// The place to use for `wanted`, given the rectangles of the screens: `wanted` itself, or the centered default.
    [[nodiscard]] static QRect sanePlace(const QRect& wanted, const QList<QRect>& screens);
    static constexpr QSize kMinSize{640, 400};

protected:
    bool event(QEvent* event) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    TitleBar* m_bar{nullptr};
    QMenuBar* m_menus;
    bool m_maximizeWhenShown{false};
    QRect m_normal; // where it is when it isn't maximized
};

/// Give every dialog and message box such a bar from now on. The title bars that Windows still draws, as for a floating panel, get the
/// colors of the theme, which needs Windows 11.
void useOwnTitleBars();

}  // namespace chrome
