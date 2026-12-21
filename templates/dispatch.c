/* SPDX-License-Identifier: Apache-2.0 */

typedef void (*ui_hook_t)(mui_obj_t *obj, mui_event_t event);
typedef struct { const char *id; const char *script[3]; ui_hook_t hook[3]; } ui_handlers_t;

/* Sends a click, a change, or a submit to the hook, the script function, or the screen change
 * that the element names. A name that starts with @ is a goto or back attribute. */
static void ui_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)
{
    const ui_handlers_t *h = (const ui_handlers_t *)user;
    int i = (int)ev;
    if (i < 0 || i > 2) return;
    if (h->hook[i]) { h->hook[i](obj, ev); return; }
    if (!h->script[i]) return;
#if UI_NAV
    if (h->script[i][0] == '@') {
#if MUI_USE_TOUCH_EXTRAS
        mui_event_stop();             /* the innermost goto or back wins */
#endif
        ui_navigate_request(strcmp(h->script[i], "@back") ? h->script[i] + 6 : "");
        return;
    }
#endif
#if UI_MUIS
    ui_script_call(h->script[i], h->id);
#endif
    (void)obj;
}

