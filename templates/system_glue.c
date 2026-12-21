/* SPDX-License-Identifier: Apache-2.0 */
/* ---- what else the scripts ask for */

#ifndef UI_TIMERS
#define UI_TIMERS 8               /* Timers that run at once. */
#endif

static struct { int id; uint32_t ms, left; bool every; char name[24]; } g_timers[UI_TIMERS];
static int g_timer_id;

/* ---- rows that items() gave, and handlers that on() attached */

#ifndef UI_ROWS
#define UI_ROWS 8                 /* List boxes, combo boxes, and rollers with rows from a script. */
#endif
#ifndef UI_ON
#define UI_ON 8                   /* Elements with a handler from a script. */
#endif

static struct { mui_obj_t *obj; void *block; } g_rows[UI_ROWS];
static struct {
    mui_obj_t *obj;
    ui_handlers_t handlers;
#ifdef UI_DIALOGS
    ui_dialog_t dialog;
#endif
    char id[32], name[3][32];
} g_on[UI_ON];
static uint32_t g_millis;

static bool ui_on_used(int i)
{
    const mui_obj_t *o = g_on[i].obj;
    if (!o || !mui_obj_valid(o)) return false;
#ifdef UI_DIALOGS
    if (o->user == &g_on[i].dialog) return true;
#endif
    return o->user == &g_on[i].handlers;
}

/* Sets or, with no name, removes the handler of one event. */
static bool ui_on(mui_obj_t *o, const char *id, int ev, const char *name)
{
    const ui_handlers_t *now = NULL;
    if (o->cb == ui_dispatch) now = (const ui_handlers_t *)o->user;
#ifdef UI_DIALOGS
    if (o->cb == ui_dialog_dispatch) now = ((const ui_dialog_t *)o->user)->handlers;
#endif
    if (!name && !now) return true;
    if (name && strlen(name) >= sizeof g_on[0].name[0]) return false;
    int at = -1;
    for (int i = 0; i < UI_ON; i++)
        if (g_on[i].obj == o && ui_on_used(i)) at = i;
    if (at < 0) {
        for (int i = 0; at < 0 && i < UI_ON; i++)
            if (!ui_on_used(i)) at = i;
        if (at < 0) {
            muis_print("on(): no room for another element. Build with a larger UI_ON.");
            return false;
        }
        memset(&g_on[at], 0, sizeof g_on[at]);
        if (now) g_on[at].handlers = *now;
        else if (strcmp(id, "~self") && strlen(id) < sizeof g_on[at].id) strcpy(g_on[at].id, id);
        if (!now) g_on[at].handlers.id = g_on[at].id;
        g_on[at].obj = o;
    }
    g_on[at].handlers.hook[ev] = NULL;
    g_on[at].handlers.script[ev] = name ? strcpy(g_on[at].name[ev], name) : NULL;
#ifdef UI_DIALOGS
    if (o->cb == ui_dialog_dispatch) {
        if (o->user != &g_on[at].dialog) g_on[at].dialog = *(const ui_dialog_t *)o->user;
        g_on[at].dialog.handlers = &g_on[at].handlers;
        mui_obj_set_callback(o, ui_dialog_dispatch, &g_on[at].dialog);
        return true;
    }
#endif
    mui_obj_set_callback(o, ui_dispatch, &g_on[at].handlers);
    return true;
}

/* Gives a list its rows from the text "a|b|c", and keeps a copy of them. */
static bool ui_items(mui_obj_t *o, const char *text)
{
    void (*set)(mui_obj_t *, const char *const *, uint16_t) = NULL;
#if MUI_USE_LISTBOX
    if (mui_is_listbox(o)) set = mui_listbox_set_items;
#endif
#if MUI_USE_COMBOBOX
    if (mui_is_combobox(o)) set = mui_combobox_set_items;
#endif
#if MUI_USE_ROLLER
    if (mui_is_roller(o)) set = mui_roller_set_items;
#endif
    if (!set) return false;
    int at = -1;
    for (int i = 0; i < UI_ROWS; i++)
        if (g_rows[i].obj == o) at = i;
    for (int i = 0; at < 0 && i < UI_ROWS; i++)
        if (!g_rows[i].obj || !mui_obj_valid(g_rows[i].obj)) at = i;
    if (at < 0) {
        muis_print("items(): no room for another list. Build with a larger UI_ROWS.");
        return false;
    }
    const size_t len = strlen(text);
    size_t count = len ? 1 : 0;
    for (size_t i = 0; i < len; i++) count += text[i] == '|';
    if (count > 32) count = 32;
    const char **rows = (const char **)mui_malloc(count * sizeof *rows + len + 1);
    if (!rows) return false;
    char *p = (char *)(rows + count);
    memcpy(p, text, len + 1);
    for (size_t i = 0; i < count; i++) {
        rows[i] = p;
        p = strchr(p, '|');
        if (p) *p++ = 0;
    }
    set(o, rows, (uint16_t)count);
    mui_free(g_rows[at].block);
    g_rows[at].block = (void *)rows;
    g_rows[at].obj = o;
    return true;
}

/* A screen that goes away takes its timers, rows, and handlers with it. */
static void ui_timers_clear(void)
{
    for (int i = 0; i < UI_ROWS; i++) mui_free(g_rows[i].block);
    memset(g_rows, 0, sizeof g_rows);
    memset(g_on, 0, sizeof g_on);
    memset(g_timers, 0, sizeof g_timers);
}

static void ui_timers_run(uint32_t ms)
{
    g_millis += ms;
    for (int i = 0; i < UI_TIMERS; i++) {
        if (!g_timers[i].id) continue;
        if (g_timers[i].left > ms) {
            g_timers[i].left -= ms;
            continue;
        }
        char name[24];
        memcpy(name, g_timers[i].name, sizeof name);
        if (g_timers[i].every) g_timers[i].left = g_timers[i].ms;
        else g_timers[i].id = 0;
        ui_script_call(name, "");
    }
}

#if MUI_USE_ANIM
static void ui_set_value(void *target, int32_t v)
{
    mui_obj_t *o = (mui_obj_t *)target;
    if (!mui_obj_valid(o)) return;
#if MUI_USE_SLIDER
    if (mui_is_slider(o)) mui_slider_set(o, (int16_t)v);
#endif
#if MUI_USE_PROGRESS
    if (mui_is_progress(o)) mui_progress_set(o, (int16_t)v);
#endif
#if MUI_USE_ARC
    if (mui_is_arc(o)) mui_arc_set(o, (int16_t)v);
#endif
#if MUI_USE_SCROLLBAR
    if (mui_is_scrollbar(o)) mui_scrollbar_set(o, (int16_t)v);
#endif
}
#endif

static bool ui_animate(const char *id, const char *n, int32_t to, int32_t ms, int32_t easing)
{
    mui_obj_t *o = ui_element(id);
    int32_t from = 0;
    const char *text = NULL;
    if (!o || ms < 0 || ms > 65535 || !muis_element_get(id, n, &from, &text) || text) return false;
#if MUI_USE_ANIM
    /* the order of the names that animate() takes */
    static const mui_ease_t eases[] = {
        MUI_EASE_LINEAR, MUI_EASE_IN, MUI_EASE_OUT, MUI_EASE_IN_OUT,
#if MUI_USE_ANIM
        MUI_EASE_OVERSHOOT, MUI_EASE_BOUNCE
#endif
    };
    const mui_ease_t ease = (uint32_t)easing < sizeof eases / sizeof eases[0] ? eases[easing] : MUI_EASE_OUT;
    if (!strcmp(n, "x")) return mui_obj_animate(o, MUI_PROP_X, to, (uint16_t)ms, ease);
    if (!strcmp(n, "y")) return mui_obj_animate(o, MUI_PROP_Y, to, (uint16_t)ms, ease);
    if (!strcmp(n, "w")) return mui_obj_animate(o, MUI_PROP_WIDTH, to, (uint16_t)ms, ease);
    if (!strcmp(n, "h")) return mui_obj_animate(o, MUI_PROP_HEIGHT, to, (uint16_t)ms, ease);
#if MUI_USE_OPACITY
    if (!strcmp(n, "opacity")) return mui_obj_animate(o, MUI_PROP_OPACITY, to, (uint16_t)ms, ease);
#endif
    if (!strcmp(n, "value")) {
        mui_anim_t a;
        memset(&a, 0, sizeof a);
        a.target = o;
        a.set = ui_set_value;
        a.from = from;
        a.to = to;
        a.duration_ms = (uint16_t)ms;
        a.ease = ease;
        return mui_anim_start(&a);
    }
#else
    (void)easing;
#endif
    return muis_element_set(id, n, to, NULL);
}

bool muis_system(unsigned what, const int32_t *numbers, const char *const *texts, int32_t *result)
{
    switch (what) {
    case MUIS_SYS_AFTER:
    case MUIS_SYS_EVERY:
        for (int i = 0; numbers[0] >= 0 && i < UI_TIMERS; i++) {
            if (g_timers[i].id || strlen(texts[0]) >= sizeof g_timers[i].name) continue;
            g_timers[i].id = ++g_timer_id;
            g_timers[i].ms = g_timers[i].left = (uint32_t)numbers[0];
            g_timers[i].every = what == MUIS_SYS_EVERY;
            strcpy(g_timers[i].name, texts[0]);
            *result = g_timers[i].id;
            break;
        }
        return true;
    case MUIS_SYS_CANCEL:
        for (int i = 0; i < UI_TIMERS; i++)
            if (numbers[0] && g_timers[i].id == numbers[0]) {
                g_timers[i].id = 0;
                *result = 1;
            }
        return true;
    case MUIS_SYS_NAVIGATE:
        if (ui_find(texts[0])) {
            ui_navigate_request(texts[0]);
            *result = 1;
        }
        return true;
    case MUIS_SYS_BACK:
        if (g_depth > 0) {
            ui_navigate_request("");
            *result = 1;
        }
        return true;
    case MUIS_SYS_FIND:
        *result = ui_element(texts[0]) != NULL;
        return true;
    case MUIS_SYS_SOURCE: {         /* texts[0] is a buffer of 32 bytes for the id */
#if MUI_USE_TOUCH_EXTRAS
        const mui_obj_t *from = mui_event_source();
        const ui_element_t *e = from && g_current ? g_current->elements : NULL;
        for (; e && e->id; e++)
            if (*e->object == from && strlen(e->id) < 32) {
                strcpy((char *)texts[0], e->id);
                *result = 1;
                break;
            }
#endif
        return true;
    }
    case MUIS_SYS_MILLIS:
        *result = (int32_t)g_millis;
        return true;
    case MUIS_SYS_STOP:
#if MUI_USE_TOUCH_EXTRAS
        mui_event_stop();
#endif
        return true;
    default:
        break;
    }
    mui_obj_t *o = ui_element(texts[0]);
    if (!o) return false;
    switch (what) {
    case MUIS_SYS_ON:
        *result = ui_on(o, texts[0], numbers[0] % 3, texts[1]);
        return true;
    case MUIS_SYS_OFF:
        *result = ui_on(o, texts[0], numbers[0] % 3, NULL);
        return true;
    case MUIS_SYS_GET: {
        int32_t n = 0;
        const char *text = NULL;
        *result = muis_element_get(texts[0], texts[1], &n, &text) && !text ? n : 0;
        return true;
    }
    case MUIS_SYS_SET:
        *result = muis_element_set(texts[0], texts[1], numbers[0], NULL);
        return true;
    case MUIS_SYS_ITEMS:
        *result = ui_items(o, texts[1]);
        return true;
    case MUIS_SYS_FOCUS:
        mui_focus(o);
        *result = 1;
        return true;
    case MUIS_SYS_POINT_SET:        /* the series, the point or -1 to push, and the value */
    case MUIS_SYS_POINT:
#if MUI_USE_CHART
        if (mui_is_chart(o) && (uint32_t)numbers[0] <= 255 && numbers[1] >= -1 && numbers[1] <= 0xFFFF) {
            const uint8_t series = (uint8_t)numbers[0];
            if (what == MUIS_SYS_POINT_SET) {
                const int16_t v = (int16_t)(numbers[2] < -32768 ? -32768 : numbers[2] > 32767 ? 32767 : numbers[2]);
                if (numbers[1] < 0) mui_chart_push(o, series, v);
                else mui_chart_set(o, series, (uint16_t)numbers[1], v);
                *result = 1;
            } else *result = mui_chart_value(o, series, (uint16_t)numbers[1]);
            return true;
        }
#endif
        return false;
    case MUIS_SYS_REMOVE:
        mui_obj_delete(o);
        *result = 1;
        return true;
    case MUIS_SYS_CLEAR:
        while (o->child) mui_obj_delete(o->child);
        *result = 1;
        return true;
    case MUIS_SYS_ANIMATE:
        *result = ui_animate(texts[0], texts[1], numbers[0], numbers[1], numbers[2]);
        return true;
    case MUIS_SYS_IS: {
        static const char *const names[] = { "x", "y", "w", "h", "hidden", "enabled", "opacity", "checked", "value",
                                             "selected", "choice", "text" };
        int32_t n = 0;
        const char *text = NULL;
        if ((uint32_t)numbers[0] >= sizeof names / sizeof names[0]) return false;
        *result = muis_element_get(texts[0], names[numbers[0]], &n, &text);
        return true;
    }
    default:
        return false;
    }
}

