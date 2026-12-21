/* SPDX-License-Identifier: Apache-2.0 */
};

#define UI_SCREEN_COUNT (sizeof k_screens / sizeof k_screens[0])
#define UI_STACK 4

static const ui_screen_t *g_current;
static const ui_screen_t *g_stack[UI_STACK];
static int g_depth;

static const ui_screen_t *ui_find(const char *name)
{
    for (size_t i = 0; i < UI_SCREEN_COUNT; i++)
        if (!strcmp(k_screens[i].name, name)) return &k_screens[i];
    return NULL;
}

static bool ui_open(const ui_screen_t *s)
{
#if UI_MUIS
    if (g_current) muis_enter(0);     /* on_close, while its screen is still there */
#endif
    if (g_current) g_current->destroy();
    g_current = NULL;
#ifdef UI_COPIES
    /* a dialog of a template is not a child of the screen */
    for (int i = 0; i < UI_COPIES; i++)
        if (g_copies[i].root && mui_obj_valid(g_copies[i].root)) mui_obj_delete(g_copies[i].root);
    memset(g_copies, 0, sizeof g_copies);
#endif
    if (!s->create()) { s->destroy(); return false; }
    g_current = s;
#if UI_MUIS
    ui_timers_clear();
    muis_enter(s->number);
    muis_bind();
#endif
    return true;
}

bool ui_show(const char *screen)
{
    const ui_screen_t *s = ui_find(screen);
    if (!s) return false;
    g_depth = 0;
    return ui_open(s);
}

