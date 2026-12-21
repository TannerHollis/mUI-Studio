// SPDX-License-Identifier: GPL-3.0-only
#include "ui/ThemeManager.h"

#include <QApplication>

ThemeManager &ThemeManager::instance()
{
    static ThemeManager m;
    return m;
}

void ThemeManager::setMode(Theme::Mode mode, bool remember)
{
    m_mode = mode;
    if (remember) Theme::save(mode);
    Theme::apply(*qApp, mode);
    emit themeChanged();
}

void ThemeManager::start()
{
    setMode(Theme::load(), false);
}
