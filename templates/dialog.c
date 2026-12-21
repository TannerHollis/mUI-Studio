/* SPDX-License-Identifier: Apache-2.0 */
/* A dialog deletes itself when the user answers. This runs the handler while the dialog still
 * exists, so that it can read `who->choice`, and then clears the pointers to it, so that
 * nothing reads a deleted dialog afterward. */
#define UI_DIALOGS 1
typedef struct { const ui_handlers_t *handlers; mui_obj_t **id; mui_obj_t **popup; } ui_dialog_t;

static void ui_dialog_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)
{
    const ui_dialog_t *d = (const ui_dialog_t *)user;
    ui_dispatch(obj, ev, (void *)d->handlers);
    if (ev != MUI_EV_CLICKED) return;
    if (d->id) *d->id = NULL;
    *d->popup = NULL;
}

