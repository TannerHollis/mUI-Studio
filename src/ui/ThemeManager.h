// SPDX-License-Identifier: GPL-3.0-only
// Switches Studio between its light and dark themes while it runs, remembers the
// choice, and tells every widget that draws its own colors to redraw.
//
// A widget that paints with Theme::colors() connects to themeChanged() and
// repaints. A widget that sets its colors with a style sheet connects too, and
// sets the sheet again.
#pragma once

#include <QObject>

#include "ui/Theme.h"

class ThemeManager : public QObject {
    Q_OBJECT
public:
    static ThemeManager &instance();

    const ThemeColors &colors() const { return Theme::colors(); }
    Theme::Mode mode() const { return m_mode; }

    // Applies a theme to the whole application and emits themeChanged().
    // The choice is stored in the settings unless `remember` is false.
    void setMode(Theme::Mode mode, bool remember = true);

    // Reads the stored choice and applies it. Call it once, before any window opens.
    void start();

signals:
    // The colors changed. Draw again, and set any style sheet again.
    void themeChanged();

private:
    ThemeManager() = default;
    Theme::Mode m_mode = Theme::Mode::System;
};
