/* SPDX-License-Identifier: Apache-2.0 */
void ui_tick(uint32_t ms)
{
    mui_tick(ms);
#if UI_MUIS
    ui_timers_run(ms);
#endif
#if UI_NAV
    if (g_nav_set) {
        g_nav_set = false;
        if (g_nav[0]) {
            const ui_screen_t *s = ui_find(g_nav);
            if (s) {
                if (g_depth < UI_STACK) g_stack[g_depth++] = g_current;
                ui_open(s);
            }
        } else if (g_depth > 0) {
            ui_open(g_stack[--g_depth]);
        }
    }
#endif
#if UI_MUIS
    muis_bind();
#endif
}
