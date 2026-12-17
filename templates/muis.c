/* muis: the support layer for scripts that mUI Studio turned into C. */
#include "muis.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>


/* ------------------------------------------------------------------- state */

static const muis_script_t *g_script;
static jmp_buf *g_abort;
static void (*g_log)(const char *);
static bool g_failed;                   /* set when a mistake stopped the code that was running */

static char g_line[96];                 /* what print wrote outside begin() */
static size_t g_line_len;
static char g_text[MUI_SCRIPT_TEXT];    /* what print wrote after begin() */
static size_t g_text_len;
static bool g_collect;
static char g_read[MUI_SCRIPT_TEXT];    /* the text that the last element.text read */

void muis_set_log(void (*log)(const char *text)) { g_log = log; }

static void emit(const char *text)
{
    if (g_log) g_log(text);
}

/* A mistake that the runtime reports and goes on after. */
static muis_val soft(const char *message)
{
    emit(message);
    return 0;
}

/* A mistake that stops the running script, as it does in the runtime. */
static muis_val hard(const char *message)
{
    g_failed = true;
    emit(message);
    if (g_abort) longjmp(*g_abort, 1);
    return 0;
}

static void run_guarded(void (*fn)(void *), void *arg)
{
    jmp_buf here;
    jmp_buf *outer = g_abort;
    g_abort = &here;
    if (!setjmp(here)) fn(arg);
    g_abort = outer;
}

/* What the bindings need to hear about. These do nothing when the program has no bindings. */
#if MUI_SCRIPT_BINDS
static void note_read(mui_obj_t *o);
static void touch(mui_obj_t *o);
static void touch_variables(void);
static void touch_all(void);
#define NOTE_READ(o) note_read(o)
#define TOUCH(o) touch(o)
#define TOUCH_VARIABLES() touch_variables()
#define TOUCH_ALL() touch_all()
#if MUI_CFG_ANIM
static void touch_animation(mui_obj_t *o);
#define TOUCH_ANIMATION(o) touch_animation(o)
#endif
#else
#define NOTE_READ(o) ((void)0)
#define TOUCH(o) ((void)0)
#define TOUCH_VARIABLES() ((void)0)
#define TOUCH_ALL() ((void)0)
#endif
#ifndef TOUCH_ANIMATION
#define TOUCH_ANIMATION(o) ((void)0)
#endif

/* ------------------------------------------------------------------ strings */

/* The text of a value that is a string, or NULL. A builtin must check, because
 * a script can pass a number where a string belongs. */
static const char *str_of(muis_val v)
{
    const char *p = (const char *)v;
    if (g_script && g_script->pool && p >= g_script->pool && p < g_script->pool + g_script->pool_size) return p;
    if (p == g_text) return g_text;
    if (p == g_read) return g_read;
    return NULL;
}

const char *muis_argtext(muis_val v)
{
    static char number[16];
    const char *s = str_of(v);
    if (s) return s;
    snprintf(number, sizeof number, "%d", (int)v);
    return number;
}

/* ---------------------------------------------------------------- operators */

muis_val muis_div(muis_val a, muis_val b) { return b ? a / b : hard("script: division by zero"); }
muis_val muis_mod(muis_val a, muis_val b) { return b ? a % b : hard("script: division by zero"); }
muis_val muis_shl(muis_val a, muis_val b) { return (b < 0 || b >= (muis_val)(sizeof(muis_val) * 8)) ? 0 : (muis_val)((uintptr_t)a << b); }
muis_val muis_shr(muis_val a, muis_val b) { return (b < 0 || b >= (muis_val)(sizeof(muis_val) * 8)) ? 0 : (a >> b); }

void muis_ainit(muis_val *a, int length)
{
    a[0] = length;
    for (int i = 1; i <= length; i++) a[i] = 0;
}

muis_val muis_aget(const muis_val *a, muis_val i)
{
    if (i == -1) return a[0];
    if (i < 0 || i >= a[0]) return hard("script: index out of bounds");
    return a[1 + i];
}

void muis_aset(muis_val *a, muis_val i, muis_val v)
{
    if (i < 0 || i >= a[0]) { hard("script: index out of bounds"); return; }
    a[1 + i] = v;
}

/* ----------------------------------------------------------------- elements */

static mui_obj_t *obj_for(muis_val h)
{
    mui_obj_t *o = (mui_obj_t *)h;
    return (h && mui_obj_valid(o)) ? o : NULL;
}

muis_val muis_elem(const char *id)
{
    if (g_script && g_script->ids)
        for (const muis_id_t *e = g_script->ids; e->id; e++)
            if (!strcmp(e->id, id)) {
                if (*e->obj && mui_obj_valid(*e->obj)) return (muis_val)*e->obj;    /* a dialog deletes itself */
                break;
            }
    return hard("script: no such element");
}

muis_val muis_find(muis_val id)
{
    const char *name = str_of(id);
    if (name && g_script && g_script->ids)
        for (const muis_id_t *e = g_script->ids; e->id; e++)
            if (!strcmp(e->id, name)) return (*e->obj && mui_obj_valid(*e->obj)) ? (muis_val)*e->obj : 0;
    return 0;
}

/* The members of an element. This mirrors rt/src/mui_rt_props.c, so a script
 * sees the same members in the exported code as it does in the runtime.
 *
 * It covers these rows of rt/src/mui_rt_schema.c, the runtime's table of members:
 *   every tag:  x, y, w, h, hidden, enabled, opacity
 *   label:      text          textfield:  text         button: text
 *   checkbox:   checked       toggle:     checked      slider: value
 *   progress:   value
 *   tabview:    selected      dialog:     choice (read-only)
 * Add a row here when the table gains a member that the widgets support, and a
 * test in studio/tests/test_core.cpp compares Studio's attributes with the table. */

typedef enum { P_NONE, P_NUM, P_STR } prop_kind_t;

static prop_kind_t prop_get(mui_obj_t *o, const char *n, int32_t *num, const char **str)
{
    if (!strcmp(n, "x")) { *num = o->rect.x; return P_NUM; }
    if (!strcmp(n, "y")) { *num = o->rect.y; return P_NUM; }
    if (!strcmp(n, "w")) { *num = o->rect.w; return P_NUM; }
    if (!strcmp(n, "h")) { *num = o->rect.h; return P_NUM; }
    if (!strcmp(n, "hidden")) { *num = (o->flags & MUI_F_HIDDEN) != 0; return P_NUM; }
    if (!strcmp(n, "enabled")) { *num = !(o->flags & MUI_F_DISABLED); return P_NUM; }
#if MUI_CFG_OPACITY
    if (!strcmp(n, "opacity")) { *num = mui_obj_opacity(o); return P_NUM; }
#endif
    if (!strcmp(n, "text")) {
        const char *t = NULL;
#if MUI_USE_LABEL
        if (mui_is_label(o)) t = mui_label_text(o);
#endif
#if MUI_USE_TEXTFIELD
        if (mui_is_textfield(o)) t = mui_textfield_text(o);
#endif
#if MUI_USE_BUTTON
        if (mui_is_button(o)) t = mui_button_text(o);
#endif
        if (!t) return P_NONE;
        *str = t;
        return P_STR;
    }
#if MUI_USE_CHECKBOX
    if (!strcmp(n, "checked") && mui_is_checkbox(o)) { *num = mui_checkbox_checked(o); return P_NUM; }
#endif
#if MUI_USE_TOGGLE
    if (!strcmp(n, "checked") && mui_is_toggle(o)) { *num = mui_toggle_on(o); return P_NUM; }
#endif
#if MUI_USE_TABVIEW
    if (!strcmp(n, "selected") && mui_is_tabview(o)) { *num = mui_tabview_selected(o); return P_NUM; }
#endif
#if MUI_USE_DIALOG
    if (!strcmp(n, "choice") && mui_is_dialog(o)) { *num = mui_dialog_choice(o); return P_NUM; }
#endif
#if MUI_USE_SLIDER
    if (!strcmp(n, "value") && mui_is_slider(o)) { *num = mui_slider_value(o); return P_NUM; }
#endif
#if MUI_USE_PROGRESS
    if (!strcmp(n, "value") && mui_is_progress(o)) { *num = mui_progress_value(o); return P_NUM; }
#endif
    return P_NONE;
}

static bool prop_set_num(mui_obj_t *o, const char *n, int32_t v)
{
    if (!strcmp(n, "x")) mui_obj_set_pos(o, (int16_t)v, o->rect.y);
    else if (!strcmp(n, "y")) mui_obj_set_pos(o, o->rect.x, (int16_t)v);
    else if (!strcmp(n, "w")) mui_obj_set_size(o, (int16_t)v, o->rect.h);
    else if (!strcmp(n, "h")) mui_obj_set_size(o, o->rect.w, (int16_t)v);
    else if (!strcmp(n, "hidden")) mui_obj_set_hidden(o, v != 0);
    else if (!strcmp(n, "enabled")) mui_obj_set_enabled(o, v != 0);
#if MUI_CFG_OPACITY
    else if (!strcmp(n, "opacity")) mui_obj_set_opacity(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v));
#endif
    else if (!strcmp(n, "checked")) {
#if MUI_USE_CHECKBOX
        if (mui_is_checkbox(o)) { mui_checkbox_set(o, v != 0); return true; }
#endif
#if MUI_USE_TOGGLE
        if (mui_is_toggle(o)) { mui_toggle_set(o, v != 0); return true; }
#endif
        return false;
    } else if (!strcmp(n, "selected")) {
#if MUI_USE_TABVIEW
        if (mui_is_tabview(o)) { mui_tabview_select(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v)); return true; }
#endif
        return false;
    } else if (!strcmp(n, "value")) {
#if MUI_USE_SLIDER
        if (mui_is_slider(o)) { mui_slider_set(o, (int16_t)v); return true; }
#endif
#if MUI_USE_PROGRESS
        if (mui_is_progress(o)) { mui_progress_set(o, (int16_t)v); return true; }
#endif
        return false;
    } else {
        return false;
    }
    return true;
}

static bool prop_set_str(mui_obj_t *o, const char *n, const char *v)
{
    if (strcmp(n, "text")) return false;
#if MUI_USE_LABEL
    if (mui_is_label(o)) { mui_label_set_text(o, v); return true; }
#endif
#if MUI_USE_BUTTON
    if (mui_is_button(o)) { mui_button_set_text(o, v); return true; }
#endif
#if MUI_USE_TEXTFIELD
    if (mui_is_textfield(o)) { mui_textfield_set(o, v); return true; }
#endif
    return false;
}

/* A number that goes to a text property becomes its decimal text. */
static bool set_prop_raw(mui_obj_t *o, const char *name, muis_val v)
{
    char number[16];
    const char *text = str_of(v);
    if (text) return prop_set_str(o, name, text);
    if (prop_set_num(o, name, (int32_t)v)) return true;
    snprintf(number, sizeof number, "%d", (int)v);
    return prop_set_str(o, name, number);
}

/* Writes a member, and tells the bindings that read the element. */
static bool set_prop(mui_obj_t *o, const char *name, muis_val v)
{
    const bool ok = set_prop_raw(o, name, v);
    if (ok) TOUCH(o);
    return ok;
}

muis_val muis_mget(muis_val h, const char *member)
{
    int32_t num = 0;
    const char *str = NULL;
    mui_obj_t *o = obj_for(h);
    if (!o) return hard("script: no such element or member");
    switch (prop_get(o, member, &num, &str)) {
    case P_NUM: NOTE_READ(o); return num;
    case P_STR:
        NOTE_READ(o);
        snprintf(g_read, sizeof g_read, "%s", str);
        return (muis_val)g_read;
    default: return hard("script: no such element or member");
    }
}

muis_val muis_mset(muis_val h, const char *member, muis_val v)
{
    mui_obj_t *o = obj_for(h);
    if (!o || !set_prop(o, member, v)) return hard("script: no such element or member");
    return v;
}

muis_val muis_get(muis_val h, muis_val prop)
{
    int32_t num = 0;
    const char *str = NULL, *name = str_of(prop);
    mui_obj_t *o = obj_for(h);
    if (!o || !name || prop_get(o, name, &num, &str) != P_NUM) return soft("get: no such element or property");
    NOTE_READ(o);
    return num;
}

muis_val muis_set(muis_val h, muis_val prop, muis_val v)
{
    mui_obj_t *o = obj_for(h);
    const char *name = str_of(prop);
    if (!o || !name) return soft("set: no such element or property");
    return set_prop(o, name, v) ? 1 : soft("set: no such element or property");
}

/* ---------------------------------------------------------------- animation */

#if MUI_CFG_ANIM
static bool animate_prop(mui_obj_t *o, const char *name, int32_t to, int32_t ms, mui_ease_t ease)
{
    mui_prop_t p;
    if (ms < 0 || ms > 65535) return false;
    if (!strcmp(name, "x")) p = MUI_PROP_X;
    else if (!strcmp(name, "y")) p = MUI_PROP_Y;
    else if (!strcmp(name, "w")) p = MUI_PROP_WIDTH;
    else if (!strcmp(name, "h")) p = MUI_PROP_HEIGHT;
    else if (!strcmp(name, "opacity")) p = MUI_PROP_OPACITY;
    else return false;
    return mui_obj_animate(o, p, to, (uint16_t)ms, ease);
}
#endif

muis_val muis_animate(muis_val h, muis_val prop, muis_val to, muis_val ms)
{
#if MUI_CFG_ANIM
    mui_obj_t *o = obj_for(h);
    const char *name = str_of(prop);
    if (!o || !name || !animate_prop(o, name, (int32_t)to, (int32_t)ms, MUI_EASE_OUT)) return soft("animate: no such element or property");
    TOUCH_ANIMATION(o);
    return 1;
#else
    (void)h; (void)prop; (void)to; (void)ms;
    return soft("animate: animation is turned off in config.h");
#endif
}

muis_val muis_method(muis_val h, const char *m, int n, const muis_val *a)
{
    mui_obj_t *o = obj_for(h);
    if (!o) return hard("script: no such element or member");
    if (!strcmp(m, "show") && n == 0) { mui_obj_set_hidden(o, false); TOUCH(o); return 1; }
    if (!strcmp(m, "hide") && n == 0) { mui_obj_set_hidden(o, true); TOUCH(o); return 1; }
    if (!strcmp(m, "enable") && n == 0) { mui_obj_set_enabled(o, true); TOUCH(o); return 1; }
    if (!strcmp(m, "disable") && n == 0) { mui_obj_set_enabled(o, false); TOUCH(o); return 1; }
#if MUI_CFG_ANIM
    if (!strcmp(m, "animate") && (n == 3 || n == 4)) {
        const char *prop = str_of(a[0]);
        mui_ease_t e = MUI_EASE_OUT;
        if (n == 4) {
            const char *ease = str_of(a[3]);
            if (!ease) return soft("animate: unknown easing");
            if (!strcmp(ease, "linear")) e = MUI_EASE_LINEAR;
            else if (!strcmp(ease, "in")) e = MUI_EASE_IN;
            else if (!strcmp(ease, "out")) e = MUI_EASE_OUT;
            else if (!strcmp(ease, "inout")) e = MUI_EASE_IN_OUT;
#if MUI_CFG_EASING_EXTRA
            else if (!strcmp(ease, "overshoot")) e = MUI_EASE_OVERSHOOT;
            else if (!strcmp(ease, "bounce")) e = MUI_EASE_BOUNCE;
#endif
            else return soft("animate: unknown easing");
        }
        if (!prop || !animate_prop(o, prop, (int32_t)a[1], (int32_t)a[2], e)) return soft("animate: no such element or property");
        TOUCH_ANIMATION(o);
        return 1;
    }
#endif
    return hard("script: no such method");
}

/* -------------------------------------------------------------------- print */

void muis_pstr(const char *text)
{
    for (; *text; text++) {
        if (g_collect) {
            if (g_text_len < sizeof g_text - 1) g_text[g_text_len++] = *text;
        } else {
            if (g_line_len == sizeof g_line - 1) { g_line[g_line_len] = 0; emit(g_line); g_line_len = 0; }
            g_line[g_line_len++] = *text;
        }
    }
}

void muis_pnum(muis_val v)
{
    char number[24];
    snprintf(number, sizeof number, "%d", (int)v);
    muis_pstr(number);
}

void muis_pnl(void)
{
    if (g_collect) {
        if (g_text_len < sizeof g_text - 1) g_text[g_text_len++] = '\n';
        return;
    }
    g_line[g_line_len] = 0;
    if (g_line_len) emit(g_line);
    g_line_len = 0;
}

muis_val muis_begin(void)
{
    g_collect = true;
    g_text_len = 0;
    return 0;
}

muis_val muis_text(void)
{
    g_collect = false;
    while (g_text_len && g_text[g_text_len - 1] == '\n') g_text_len--;
    g_text[g_text_len] = 0;
    return (muis_val)g_text;
}

muis_val muis_log(muis_val v)
{
    emit(muis_argtext(v));
    return 0;
}

/* ------------------------------------------------------------------- timers */

static const muis_entry_t *find_function(const char *name)
{
    if (g_script && g_script->funcs)
        for (const muis_entry_t *e = g_script->funcs; e->name; e++)
            if (!strcmp(e->name, name)) return e;
    return NULL;
}

#if MUI_SCRIPT_TIMERS
static struct { const char *fn; uint32_t left, every; uint8_t repeat, active; } g_timers[MUI_SCRIPT_TIMERS];

muis_val muis_timer(muis_val ms, int repeat, muis_val function)
{
    const char *name = str_of(function);
    if (ms < 0 || !name) return soft("timer: needs a time and a function name");
    for (int i = 0; i < MUI_SCRIPT_TIMERS; i++) {
        if (g_timers[i].active) continue;
        g_timers[i].fn = name;
        g_timers[i].left = g_timers[i].every = (uint32_t)ms;
        g_timers[i].repeat = (uint8_t)repeat;
        g_timers[i].active = 1;
        return i + 1;
    }
    return soft("timer: no free timer");
}

muis_val muis_cancel(muis_val t)
{
    if (t < 1 || t > MUI_SCRIPT_TIMERS || !g_timers[t - 1].active) return 0;
    g_timers[t - 1].active = 0;
    return 1;
}

static void call_entry(const muis_entry_t *e, muis_val a, muis_val b);

void muis_tick(uint32_t ms)
{
    for (int i = 0; i < MUI_SCRIPT_TIMERS; i++) {
        const muis_entry_t *e;
        const char *name;
        if (!g_timers[i].active) continue;
        if (g_timers[i].left > ms) { g_timers[i].left -= ms; continue; }
        name = g_timers[i].fn;
        if (g_timers[i].repeat) g_timers[i].left = g_timers[i].every ? g_timers[i].every : 1;
        else g_timers[i].active = 0;
        e = find_function(name);
        if (!e || e->params != 0) { emit("timer: the function must exist, and take no parameters"); continue; }
        call_entry(e, 0, 0);
    }
}
#else
muis_val muis_timer(muis_val ms, int repeat, muis_val function) { (void)ms; (void)repeat; (void)function; return soft("timer: timers are turned off in config.h"); }
muis_val muis_cancel(muis_val t) { (void)t; return 0; }
void muis_tick(uint32_t ms) { (void)ms; }
#endif

/* ------------------------------------------------------------------ running */

typedef struct { const muis_entry_t *entry; muis_val a, b; } call_t;

static void call_thunk(void *p)
{
    const call_t *c = (const call_t *)p;
    c->entry->fn(c->a, c->b);
}

static void call_entry(const muis_entry_t *e, muis_val a, muis_val b)
{
    call_t c;
    c.entry = e;
    c.a = a;
    c.b = b;
    run_guarded(call_thunk, &c);
    TOUCH_VARIABLES();                  /* a variable may have changed, even when the code failed */
}

static void init_thunk(void *p)
{
    (void)p;
    g_script->init();
}

#if MUI_SCRIPT_ON
static void on_reset(void);
#endif
#if MUI_SCRIPT_BINDS
static void bind_reset(void);
#endif

void muis_load(const muis_script_t *script)
{
    g_script = script;
    g_collect = false;
    g_text_len = 0;
    g_line_len = 0;
#if MUI_SCRIPT_TIMERS
    memset(g_timers, 0, sizeof g_timers);
#endif
#if MUI_SCRIPT_ON
    on_reset();
#endif
#if MUI_SCRIPT_BINDS
    bind_reset();                       /* a change of screen drops the bindings */
#endif
    if (script && script->init) run_guarded(init_thunk, NULL);
    TOUCH_VARIABLES();
}

void muis_dispatch(const char *function, muis_val element, muis_val event)
{
    const muis_entry_t *e = find_function(function);
    if (!e || e->params != 2 || !e->fn) { emit("handler: the function must exist, and take 2 parameters"); return; }
    call_entry(e, element, event);
}

/* ---------------------------------------------------------------------- store */

#if MUI_SCRIPT_STORE
/* The numbers live in your storage, so nothing is cached here. A write reaches ui_store_set() at once,
 * and every read calls ui_store_get(), as in the runtime. A missing key reads 0. */
muis_val muis_store_get(const char *key)
{
    int32_t v = 0;
    return ui_store_get(key, &v) ? (muis_val)v : 0;
}

muis_val muis_store_set(const char *key, muis_val value)
{
    if (str_of(value)) return hard("store: a store holds numbers, not text");
    if (!ui_store_set(key, (int32_t)value)) return hard("store: can't write the key");
    return 0;
}

muis_val muis_store_get_or(muis_val key, muis_val fallback)
{
    const char *k = str_of(key);
    int32_t v = 0;
    if (!k) return hard("store: the key must be text");
    return ui_store_get(k, &v) ? (muis_val)v : fallback;
}
#else
muis_val muis_store_get(const char *key) { (void)key; return hard("store: the store is turned off in config.h"); }
muis_val muis_store_set(const char *key, muis_val value) { (void)key; (void)value; return hard("store: the store is turned off in config.h"); }
muis_val muis_store_get_or(muis_val key, muis_val fallback) { (void)key; (void)fallback; return hard("store: the store is turned off in config.h"); }
#endif

/* ----------------------------------------------------------------------- on */

#if MUI_SCRIPT_ON
/* An element has one callback, and the callback that ui.c set may handle the events that `on`
 * leaves alone. Each record keeps that callback, and the script function for each event that `on`
 * replaced. Another `on` for the same event replaces the function, as it does in the runtime. */
typedef struct { mui_obj_t *obj; mui_event_cb_t prev; void *prev_user; const char *fn[3]; } on_rec_t;
static on_rec_t g_on[MUI_SCRIPT_ON];
static int g_on_used;

static void on_reset(void)
{
    memset(g_on, 0, sizeof g_on);
    g_on_used = 0;
}

static void on_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)
{
    const on_rec_t *r = (const on_rec_t *)user;
    if ((int)ev >= 0 && (int)ev < 3 && r->fn[(int)ev]) { muis_dispatch(r->fn[(int)ev], (muis_val)obj, (muis_val)ev); return; }
    if (r->prev) r->prev(obj, ev, r->prev_user);
}

muis_val muis_on(muis_val element, int event, const char *function)
{
    mui_obj_t *o = obj_for(element);
    on_rec_t *r = NULL;
    if (!o) return hard("on: no such element");
    if (event < 0 || event > 2) return hard("on: the event must be click, change, or submit");
    if (o->cb == on_dispatch) {
        r = (on_rec_t *)o->user;
    } else {
        for (int i = 0; i < g_on_used && !r; i++)
            if (!g_on[i].obj) r = &g_on[i];           /* a record that an element took with it */
        if (!r) {
            if (g_on_used >= MUI_SCRIPT_ON) return hard("on: no free handler");
            r = &g_on[g_on_used++];
        }
        r->obj = o;
        r->prev = o->cb;
        r->prev_user = o->user;
        r->fn[0] = r->fn[1] = r->fn[2] = NULL;
        mui_obj_set_callback(o, on_dispatch, r);
    }
    r->fn[event] = function;
    return 0;
}
#else
muis_val muis_on(muis_val element, int event, const char *function) { (void)element; (void)event; (void)function; return hard("on: handlers are turned off in config.h"); }
#endif

/* ------------------------------------------------------- add, append, remove */

#if MUI_SCRIPT_DYN
/* Forgets an element and everything under it, before it goes: the script's ids, and the records
 * of `on`. A runtime that deletes an element forgets its ids too, and a new element can take the
 * same memory, so a pointer that stays would name the wrong element. */
#if MUI_SCRIPT_BINDS
static void bind_forget(mui_obj_t *o);
#endif

static void forget(mui_obj_t *o)
{
    for (mui_obj_t *c = o->child; c; c = c->next) forget(c);
    if (g_script && g_script->ids)
        for (const muis_id_t *e = g_script->ids; e->id; e++)
            if (*e->obj == o) *e->obj = NULL;
#if MUI_SCRIPT_ON
    for (int i = 0; i < g_on_used; i++)
        if (g_on[i].obj == o) memset(&g_on[i], 0, sizeof g_on[i]);
#endif
#if MUI_SCRIPT_BINDS
    bind_forget(o);
#endif
}

static bool removable(const mui_obj_t *o)
{
    return o && o->parent && o->parent != mui_screen();     /* a screen's root goes when the screen does */
}

muis_val muis_add(muis_val element, muis_template_t build)
{
    mui_obj_t *o = obj_for(element);
    if (!o) return hard("script: no such element or member");
    return build(o) ? 1 : 0;
}

muis_val muis_append(muis_val id, muis_template_t build)
{
    const char *name = str_of(id);
    mui_obj_t *parent = NULL;
    if (!name) return soft("append: needs an id and XML text");
    if (*name) {
        parent = obj_for(muis_find(id));
        if (!parent) return soft("append: the XML or the parent is wrong");
    }
    return build(parent) ? 1 : soft("append: the XML or the parent is wrong");
}

muis_val muis_remove(muis_val element)
{
    mui_obj_t *o = obj_for(element);
    if (!removable(o)) return 0;
    forget(o);
    mui_obj_delete(o);
    TOUCH_ALL();
    return 1;
}

muis_val muis_clear(muis_val element)
{
    mui_obj_t *o = obj_for(element), *c, *next;
    if (!o) return hard("script: no such element or member");
    for (c = o->child; c; c = next) {
        next = c->next;
        forget(c);
        mui_obj_delete(c);
    }
    TOUCH_ALL();
    return 0;
}
#else
muis_val muis_add(muis_val element, muis_template_t build) { (void)element; (void)build; return soft("add: adding elements is turned off in config.h"); }
muis_val muis_append(muis_val id, muis_template_t build) { (void)id; (void)build; return soft("append: adding elements is turned off in config.h"); }
muis_val muis_remove(muis_val element) { (void)element; return soft("remove: removing elements is turned off in config.h"); }
muis_val muis_clear(muis_val element) { (void)element; return soft("clear: removing elements is turned off in config.h"); }
#endif

/* ------------------------------------------------------------------ bindings
 * `bind box.w = slider.value * 2` keeps the expression as a function. While the function runs, the
 * engine records the elements that it reads. An element counts as changed when the user changes it, when
 * a script writes one of its members, and when C code calls mui_rt_changed(). Every variable counts as
 * changed after script code runs. A changed element marks the bindings that read it, and muis_bind_run()
 * runs the marked ones in slot order, round after round, until nothing is marked. It stops after
 * MUI_SCRIPT_BIND_PASSES rounds and drops the rest. A number is written when it changes. A string is written
 * when it differs from the member's text. This is the runtime's engine (rt/ts/mui_rt_ts.c) in C. */

#if MUI_SCRIPT_BINDS
#define MUI_SCRIPT_BIND_DEPS 3          /* the elements that one expression can read */
#define MUI_SCRIPT_BIND_PASSES 8

typedef struct {
    mui_obj_t *dst;
    const char *member;
    muis_bindfn_t fn;
    muis_val last;
    mui_obj_t *dep[MUI_SCRIPT_BIND_DEPS];
    uint8_t ndep;
    bool primed, vars;
} bind_t;
static bind_t g_bind[MUI_SCRIPT_BINDS];
static uint16_t g_pending;              /* a bit for each binding that must run */
static uint16_t g_animating;            /* a bit for each binding that waits for an animation */
static bind_t *g_rec;                   /* the binding that is being evaluated */
static bool g_rec_full;

#if MUI_SCRIPT_WATCH
/* An element has one callback. A watch keeps the callback that was there, runs it first, and then tells
 * the bindings when the user changed the element. */
typedef struct { mui_obj_t *obj; mui_event_cb_t prev; void *prev_user; } watch_t;
static watch_t g_watch[MUI_SCRIPT_WATCH];

static void watch_dispatch(mui_obj_t *obj, mui_event_t ev, void *user)
{
    const watch_t *w = (const watch_t *)user;
    if (w->prev) w->prev(obj, ev, w->prev_user);
    if (ev == MUI_EV_CHANGED) touch(obj);
}

static void watch(mui_obj_t *o)
{
    watch_t *free_slot = NULL;
    for (int i = 0; i < MUI_SCRIPT_WATCH; i++) {
        if (g_watch[i].obj == o) return;
        if (!g_watch[i].obj && !free_slot) free_slot = &g_watch[i];
    }
    if (!free_slot) return;                         /* the user's changes won't reach this binding, as in the runtime when it can't watch */
    free_slot->obj = o;
    free_slot->prev = o->cb;
    free_slot->prev_user = o->user;
    mui_obj_set_callback(o, watch_dispatch, free_slot);
}
#endif

static void bind_reset(void)
{
    memset(g_bind, 0, sizeof g_bind);
#if MUI_SCRIPT_WATCH
    memset(g_watch, 0, sizeof g_watch);
#endif
    g_pending = g_animating = 0;
    g_rec = NULL;
}

/* Remembers that the expression being evaluated reads an element. */
static void note_read(mui_obj_t *o)
{
    if (!g_rec) return;
    for (uint8_t i = 0; i < g_rec->ndep; i++)
        if (g_rec->dep[i] == o) return;
    if (g_rec->ndep >= MUI_SCRIPT_BIND_DEPS) { g_rec_full = true; return; }
    g_rec->dep[g_rec->ndep++] = o;
#if MUI_SCRIPT_WATCH
    watch(o);
#endif
}

static void bind_drop(bind_t *b, const char *why)
{
    b->dst = NULL;
    emit(why);
}

/* Sets the bit of each binding that reads `o` in `mask`. */
static void mark_readers(mui_obj_t *o, uint16_t *mask)
{
    for (int i = 0; i < MUI_SCRIPT_BINDS; i++)
        for (uint8_t d = 0; g_bind[i].dst && d < g_bind[i].ndep; d++)
            if (g_bind[i].dep[d] == o) *mask |= (uint16_t)(1u << i);
}

static void touch(mui_obj_t *o)
{
    if (o) mark_readers(o, &g_pending);
    else touch_all();
}

static void touch_variables(void)
{
    for (int i = 0; i < MUI_SCRIPT_BINDS; i++)
        if (g_bind[i].dst && g_bind[i].vars) g_pending |= (uint16_t)(1u << i);
}

/* Something changed that nothing can see, or an element went. A binding whose element is gone is
 * dropped, and every other binding runs again. */
static void touch_all(void)
{
    for (int i = 0; i < MUI_SCRIPT_BINDS; i++) {
        bind_t *b = &g_bind[i];
        bool gone = b->dst && !mui_obj_valid(b->dst);
        for (uint8_t d = 0; b->dst && d < b->ndep; d++)
            if (!mui_obj_valid(b->dep[d])) gone = true;
        if (gone) bind_drop(b, "bind: dropped");
        else if (b->dst) g_pending |= (uint16_t)(1u << i);
    }
}

/* A script is about to delete `o`. The bindings that use it go at once, so that a new element that takes
 * its memory, or its id, doesn't inherit them. */
static void bind_forget(mui_obj_t *o)
{
    for (int i = 0; i < MUI_SCRIPT_BINDS; i++) {
        bind_t *b = &g_bind[i];
        bool uses = b->dst == o;
        for (uint8_t d = 0; b->dst && d < b->ndep; d++)
            if (b->dep[d] == o) uses = true;
        if (uses && b->dst) bind_drop(b, "bind: dropped");
    }
#if MUI_SCRIPT_WATCH
    for (int i = 0; i < MUI_SCRIPT_WATCH; i++)
        if (g_watch[i].obj == o) memset(&g_watch[i], 0, sizeof g_watch[i]);
#endif
}

#if MUI_CFG_ANIM
/* A script animated an element, so the bindings that read it run when it stops. */
static void touch_animation(mui_obj_t *o) { mark_readers(o, &g_animating); }
#endif

typedef struct { muis_bindfn_t fn; muis_val value; } eval_t;
static void eval_thunk(void *p)
{
    eval_t *e = (eval_t *)p;
    e->value = e->fn();
}

static void bind_update(bind_t *b)
{
    eval_t e;
    int32_t num;
    const char *text, *cur = NULL;
    mui_obj_t *o = b->dst;
    if (!o || !mui_obj_valid(o)) { bind_drop(b, "bind: dropped"); return; }
    b->ndep = 0;
    g_rec = b;
    g_rec_full = false;
    g_failed = false;
    e.fn = b->fn;
    e.value = 0;
    run_guarded(eval_thunk, &e);
    g_rec = NULL;
    if (g_failed) { bind_drop(b, "bind: dropped"); return; }
    if (g_rec_full) { bind_drop(b, "bind: too many sources"); return; }
    text = str_of(e.value);
    if (text) {
        if (prop_get(o, b->member, &num, &cur) != P_STR || strcmp(cur, text)) (void)set_prop(o, b->member, e.value);
    } else if (!b->primed || e.value != b->last) {
        (void)set_prop(o, b->member, e.value);
        b->last = e.value;
        b->primed = true;
    }
}

muis_val muis_bind(muis_val element, const char *member, muis_bindfn_t expression, int reads_variables)
{
    mui_obj_t *o = obj_for(element);
    bind_t *slot = NULL;
    if (!o) return hard("script: no such element or member");
    for (int i = 0; i < MUI_SCRIPT_BINDS; i++) {
        if (g_bind[i].dst == o && !strcmp(g_bind[i].member, member)) { slot = &g_bind[i]; break; }     /* bind again */
        if (!g_bind[i].dst && !slot) slot = &g_bind[i];
    }
    if (!slot) return hard("bind: no free binding");
    memset(slot, 0, sizeof *slot);
    slot->dst = o;
    slot->member = member;
    slot->fn = expression;
    slot->vars = reads_variables != 0;
    bind_update(slot);
    return slot->dst ? 0 : hard("script: no such element or member");
}

void muis_bind_run(void)
{
#if MUI_CFG_ANIM
    for (int i = 0; g_animating && i < MUI_SCRIPT_BINDS; i++) {
        bool busy = false;
        if (!(g_animating & (1u << i))) continue;
        for (uint8_t d = 0; d < g_bind[i].ndep; d++)
            if (mui_anim_running(g_bind[i].dep[d])) busy = true;
        if (!busy) { g_animating &= (uint16_t)~(1u << i); g_pending |= (uint16_t)(1u << i); }
    }
#endif
    for (int pass = 0; g_pending && pass < MUI_SCRIPT_BIND_PASSES; pass++) {
        const uint16_t run = g_pending;
        g_pending = 0;
        for (int i = 0; i < MUI_SCRIPT_BINDS; i++)
            if ((run & (1u << i)) && g_bind[i].dst) bind_update(&g_bind[i]);
    }
    for (int i = 0; g_pending && i < MUI_SCRIPT_BINDS; i++)
        if ((g_pending & (1u << i)) && g_bind[i].dst) bind_drop(&g_bind[i], "bind: loop dropped");
    g_pending = 0;
}

void mui_rt_changed(mui_obj_t *obj) { touch(obj); }
#else
muis_val muis_bind(muis_val element, const char *member, muis_bindfn_t expression, int reads_variables)
{
    (void)element; (void)member; (void)expression; (void)reads_variables;
    return hard("bind: bindings are turned off in config.h");
}
void muis_bind_run(void) {}
void mui_rt_changed(mui_obj_t *obj) { (void)obj; }
#endif

/* -------------------------------------------------------------- navigation */

muis_val muis_navigate(muis_val page)
{
#if MUI_SCRIPT_NAV
    const char *name = str_of(page);
    if (!name || !name[0]) return soft("navigate: needs a page name");
    ui_navigate_request(name);
    return 1;
#else
    (void)page;
    return soft("navigate: navigation is turned off in config.h");
#endif
}

muis_val muis_back(void)
{
#if MUI_SCRIPT_NAV
    ui_navigate_request("");
    return 1;
#else
    return soft("back: navigation is turned off in config.h");
#endif
}
