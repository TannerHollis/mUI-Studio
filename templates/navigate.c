/* SPDX-License-Identifier: Apache-2.0 */
#if UI_NAV
/* A change of screen waits for the next ui_tick(), so that a handler never deletes its own element. */
static char g_nav[24];
static bool g_nav_set;

void ui_navigate_request(const char *name)
{
    if (strlen(name) >= sizeof g_nav) return;
    strcpy(g_nav, name);
    g_nav_set = true;
}
#endif

