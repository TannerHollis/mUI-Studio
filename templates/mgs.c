/* mgs: the support layer for scripts that mgui Studio turned into C. */
#include "mgs.h"

#include <setjmp.h>
#include <stdio.h>
#include <string.h>


/* ------------------------------------------------------------------- state */

static const mgs_script_t *g_script;
static jmp_buf *g_abort;
static void (*g_log)(const char *);

static char g_line[96];                 /* what print wrote outside begin() */
static size_t g_line_len;
static char g_text[MG_SCRIPT_TEXT];     /* what print wrote after begin() */
static size_t g_text_len;
static bool g_collect;
static char g_read[MG_SCRIPT_TEXT];     /* the text that the last element.text read */

void mgs_set_log(void (*log)(const char *text)) { g_log = log; }

static void emit(const char *text)
{
    if (g_log) g_log(text);
}

/* A mistake that the runtime reports and goes on after. */
static mgs_val soft(const char *message)
{
    emit(message);
    return 0;
}

/* A mistake that stops the running script, as it does in the runtime. */
static mgs_val hard(const char *message)
{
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

/* ------------------------------------------------------------------ strings */

/* The text of a value that is a string, or NULL. A builtin must check, because
 * a script can pass a number where a string belongs. */
static const char *str_of(mgs_val v)
{
    const char *p = (const char *)v;
    if (g_script && g_script->pool && p >= g_script->pool && p < g_script->pool + g_script->pool_size) return p;
    if (p == g_text) return g_text;
    if (p == g_read) return g_read;
    return NULL;
}

const char *mgs_argtext(mgs_val v)
{
    static char number[16];
    const char *s = str_of(v);
    if (s) return s;
    snprintf(number, sizeof number, "%d", (int)v);
    return number;
}

/* ---------------------------------------------------------------- operators */

mgs_val mgs_div(mgs_val a, mgs_val b) { return b ? a / b : hard("script: division by zero"); }
mgs_val mgs_mod(mgs_val a, mgs_val b) { return b ? a % b : hard("script: division by zero"); }
mgs_val mgs_shl(mgs_val a, mgs_val b) { return (b < 0 || b >= (mgs_val)(sizeof(mgs_val) * 8)) ? 0 : (mgs_val)((uintptr_t)a << b); }
mgs_val mgs_shr(mgs_val a, mgs_val b) { return (b < 0 || b >= (mgs_val)(sizeof(mgs_val) * 8)) ? 0 : (a >> b); }

void mgs_ainit(mgs_val *a, int length)
{
    a[0] = length;
    for (int i = 1; i <= length; i++) a[i] = 0;
}

mgs_val mgs_aget(const mgs_val *a, mgs_val i)
{
    if (i == -1) return a[0];
    if (i < 0 || i >= a[0]) return hard("script: index out of bounds");
    return a[1 + i];
}

void mgs_aset(mgs_val *a, mgs_val i, mgs_val v)
{
    if (i < 0 || i >= a[0]) { hard("script: index out of bounds"); return; }
    a[1 + i] = v;
}

/* ----------------------------------------------------------------- elements */

static mg_obj_t *obj_for(mgs_val h)
{
    mg_obj_t *o = (mg_obj_t *)h;
    return (h && mg_obj_valid(o)) ? o : NULL;
}

mgs_val mgs_elem(const char *id)
{
    if (g_script && g_script->ids)
        for (const mgs_id_t *e = g_script->ids; e->id; e++)
            if (!strcmp(e->id, id)) {
                if (*e->obj && mg_obj_valid(*e->obj)) return (mgs_val)*e->obj;      /* a dialog deletes itself */
                break;
            }
    return hard("script: no such element");
}

mgs_val mgs_find(mgs_val id)
{
    const char *name = str_of(id);
    if (name && g_script && g_script->ids)
        for (const mgs_id_t *e = g_script->ids; e->id; e++)
            if (!strcmp(e->id, name)) return (*e->obj && mg_obj_valid(*e->obj)) ? (mgs_val)*e->obj : 0;
    return 0;
}

/* The members of an element. This mirrors rt/src/mg_rt_props.c, so a script
 * sees the same members in the exported code as it does in the runtime.
 *
 * It covers these rows of rt/src/mg_rt_schema.c, the runtime's table of members:
 *   every tag:  x, y, w, h, hidden, enabled, opacity
 *   label:      text          textfield:  text         button: text
 *   checkbox:   checked       toggle:     checked      slider: value
 *   progress:   value
 *   tabview:    selected      dialog:     choice (read-only)
 * Add a row here when the table gains a member that the widgets support, and a
 * test in studio/tests/test_core.cpp compares Studio's attributes with the table. */

typedef enum { P_NONE, P_NUM, P_STR } prop_kind_t;

static prop_kind_t prop_get(mg_obj_t *o, const char *n, int32_t *num, const char **str)
{
    if (!strcmp(n, "x")) { *num = o->rect.x; return P_NUM; }
    if (!strcmp(n, "y")) { *num = o->rect.y; return P_NUM; }
    if (!strcmp(n, "w")) { *num = o->rect.w; return P_NUM; }
    if (!strcmp(n, "h")) { *num = o->rect.h; return P_NUM; }
    if (!strcmp(n, "hidden")) { *num = (o->flags & MG_F_HIDDEN) != 0; return P_NUM; }
    if (!strcmp(n, "enabled")) { *num = !(o->flags & MG_F_DISABLED); return P_NUM; }
#if MG_CFG_OPACITY
    if (!strcmp(n, "opacity")) { *num = mg_obj_opacity(o); return P_NUM; }
#endif
    if (!strcmp(n, "text")) {
        const char *t = NULL;
#if MG_USE_LABEL
        if (mg_is_label(o)) t = mg_label_text(o);
#endif
#if MG_USE_TEXTFIELD
        if (mg_is_textfield(o)) t = mg_textfield_text(o);
#endif
#if MG_USE_BUTTON
        if (mg_is_button(o)) t = mg_button_text(o);
#endif
        if (!t) return P_NONE;
        *str = t;
        return P_STR;
    }
#if MG_USE_CHECKBOX
    if (!strcmp(n, "checked") && mg_is_checkbox(o)) { *num = mg_checkbox_checked(o); return P_NUM; }
#endif
#if MG_USE_TOGGLE
    if (!strcmp(n, "checked") && mg_is_toggle(o)) { *num = mg_toggle_on(o); return P_NUM; }
#endif
#if MG_USE_TABVIEW
    if (!strcmp(n, "selected") && mg_is_tabview(o)) { *num = mg_tabview_selected(o); return P_NUM; }
#endif
#if MG_USE_DIALOG
    if (!strcmp(n, "choice") && mg_is_dialog(o)) { *num = mg_dialog_choice(o); return P_NUM; }
#endif
#if MG_USE_SLIDER
    if (!strcmp(n, "value") && mg_is_slider(o)) { *num = mg_slider_value(o); return P_NUM; }
#endif
#if MG_USE_PROGRESS
    if (!strcmp(n, "value") && mg_is_progress(o)) { *num = mg_progress_value(o); return P_NUM; }
#endif
    return P_NONE;
}

static bool prop_set_num(mg_obj_t *o, const char *n, int32_t v)
{
    if (!strcmp(n, "x")) mg_obj_set_pos(o, (int16_t)v, o->rect.y);
    else if (!strcmp(n, "y")) mg_obj_set_pos(o, o->rect.x, (int16_t)v);
    else if (!strcmp(n, "w")) mg_obj_set_size(o, (int16_t)v, o->rect.h);
    else if (!strcmp(n, "h")) mg_obj_set_size(o, o->rect.w, (int16_t)v);
    else if (!strcmp(n, "hidden")) mg_obj_set_hidden(o, v != 0);
    else if (!strcmp(n, "enabled")) mg_obj_set_enabled(o, v != 0);
#if MG_CFG_OPACITY
    else if (!strcmp(n, "opacity")) mg_obj_set_opacity(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v));
#endif
    else if (!strcmp(n, "checked")) {
#if MG_USE_CHECKBOX
        if (mg_is_checkbox(o)) { mg_checkbox_set(o, v != 0); return true; }
#endif
#if MG_USE_TOGGLE
        if (mg_is_toggle(o)) { mg_toggle_set(o, v != 0); return true; }
#endif
        return false;
    } else if (!strcmp(n, "selected")) {
#if MG_USE_TABVIEW
        if (mg_is_tabview(o)) { mg_tabview_select(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v)); return true; }
#endif
        return false;
    } else if (!strcmp(n, "value")) {
#if MG_USE_SLIDER
        if (mg_is_slider(o)) { mg_slider_set(o, (int16_t)v); return true; }
#endif
#if MG_USE_PROGRESS
        if (mg_is_progress(o)) { mg_progress_set(o, (int16_t)v); return true; }
#endif
        return false;
    } else {
        return false;
    }
    return true;
}

static bool prop_set_str(mg_obj_t *o, const char *n, const char *v)
{
    if (strcmp(n, "text")) return false;
#if MG_USE_LABEL
    if (mg_is_label(o)) { mg_label_set_text(o, v); return true; }
#endif
#if MG_USE_BUTTON
    if (mg_is_button(o)) { mg_button_set_text(o, v); return true; }
#endif
#if MG_USE_TEXTFIELD
    if (mg_is_textfield(o)) { mg_textfield_set(o, v); return true; }
#endif
    return false;
}

/* A number that goes to a text property becomes its decimal text. */
static bool set_prop(mg_obj_t *o, const char *name, mgs_val v)
{
    char number[16];
    const char *text = str_of(v);
    if (text) return prop_set_str(o, name, text);
    if (prop_set_num(o, name, (int32_t)v)) return true;
    snprintf(number, sizeof number, "%d", (int)v);
    return prop_set_str(o, name, number);
}

mgs_val mgs_mget(mgs_val h, const char *member)
{
    int32_t num = 0;
    const char *str = NULL;
    mg_obj_t *o = obj_for(h);
    if (!o) return hard("script: no such element or member");
    switch (prop_get(o, member, &num, &str)) {
    case P_NUM: return num;
    case P_STR:
        snprintf(g_read, sizeof g_read, "%s", str);
        return (mgs_val)g_read;
    default: return hard("script: no such element or member");
    }
}

mgs_val mgs_mset(mgs_val h, const char *member, mgs_val v)
{
    mg_obj_t *o = obj_for(h);
    if (!o || !set_prop(o, member, v)) return hard("script: no such element or member");
    return v;
}

mgs_val mgs_get(mgs_val h, mgs_val prop)
{
    int32_t num = 0;
    const char *str = NULL, *name = str_of(prop);
    mg_obj_t *o = obj_for(h);
    if (!o || !name || prop_get(o, name, &num, &str) != P_NUM) return soft("get: no such element or property");
    return num;
}

mgs_val mgs_set(mgs_val h, mgs_val prop, mgs_val v)
{
    mg_obj_t *o = obj_for(h);
    const char *name = str_of(prop);
    if (!o || !name) return soft("set: no such element or property");
    return set_prop(o, name, v) ? 1 : soft("set: no such element or property");
}

/* ---------------------------------------------------------------- animation */

#if MG_CFG_ANIM
static bool animate_prop(mg_obj_t *o, const char *name, int32_t to, int32_t ms, mg_ease_t ease)
{
    mg_prop_t p;
    if (ms < 0 || ms > 65535) return false;
    if (!strcmp(name, "x")) p = MG_PROP_X;
    else if (!strcmp(name, "y")) p = MG_PROP_Y;
    else if (!strcmp(name, "w")) p = MG_PROP_WIDTH;
    else if (!strcmp(name, "h")) p = MG_PROP_HEIGHT;
    else if (!strcmp(name, "opacity")) p = MG_PROP_OPACITY;
    else return false;
    return mg_obj_animate(o, p, to, (uint16_t)ms, ease);
}
#endif

mgs_val mgs_animate(mgs_val h, mgs_val prop, mgs_val to, mgs_val ms)
{
#if MG_CFG_ANIM
    mg_obj_t *o = obj_for(h);
    const char *name = str_of(prop);
    if (!o || !name || !animate_prop(o, name, (int32_t)to, (int32_t)ms, MG_EASE_OUT)) return soft("animate: no such element or property");
    return 1;
#else
    (void)h; (void)prop; (void)to; (void)ms;
    return soft("animate: animation is turned off in config.h");
#endif
}

mgs_val mgs_method(mgs_val h, const char *m, int n, const mgs_val *a)
{
    mg_obj_t *o = obj_for(h);
    if (!o) return hard("script: no such element or member");
    if (!strcmp(m, "show") && n == 0) { mg_obj_set_hidden(o, false); return 1; }
    if (!strcmp(m, "hide") && n == 0) { mg_obj_set_hidden(o, true); return 1; }
    if (!strcmp(m, "enable") && n == 0) { mg_obj_set_enabled(o, true); return 1; }
    if (!strcmp(m, "disable") && n == 0) { mg_obj_set_enabled(o, false); return 1; }
#if MG_CFG_ANIM
    if (!strcmp(m, "animate") && (n == 3 || n == 4)) {
        const char *prop = str_of(a[0]);
        mg_ease_t e = MG_EASE_OUT;
        if (n == 4) {
            const char *ease = str_of(a[3]);
            if (!ease) return soft("animate: unknown easing");
            if (!strcmp(ease, "linear")) e = MG_EASE_LINEAR;
            else if (!strcmp(ease, "in")) e = MG_EASE_IN;
            else if (!strcmp(ease, "out")) e = MG_EASE_OUT;
            else if (!strcmp(ease, "inout")) e = MG_EASE_IN_OUT;
#if MG_CFG_EASING_EXTRA
            else if (!strcmp(ease, "overshoot")) e = MG_EASE_OVERSHOOT;
            else if (!strcmp(ease, "bounce")) e = MG_EASE_BOUNCE;
#endif
            else return soft("animate: unknown easing");
        }
        return (prop && animate_prop(o, prop, (int32_t)a[1], (int32_t)a[2], e)) ? 1 : soft("animate: no such element or property");
    }
#endif
    return hard("script: no such method");
}

/* -------------------------------------------------------------------- print */

void mgs_pstr(const char *text)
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

void mgs_pnum(mgs_val v)
{
    char number[24];
    snprintf(number, sizeof number, "%d", (int)v);
    mgs_pstr(number);
}

void mgs_pnl(void)
{
    if (g_collect) {
        if (g_text_len < sizeof g_text - 1) g_text[g_text_len++] = '\n';
        return;
    }
    g_line[g_line_len] = 0;
    if (g_line_len) emit(g_line);
    g_line_len = 0;
}

mgs_val mgs_begin(void)
{
    g_collect = true;
    g_text_len = 0;
    return 0;
}

mgs_val mgs_text(void)
{
    g_collect = false;
    while (g_text_len && g_text[g_text_len - 1] == '\n') g_text_len--;
    g_text[g_text_len] = 0;
    return (mgs_val)g_text;
}

mgs_val mgs_log(mgs_val v)
{
    emit(mgs_argtext(v));
    return 0;
}

/* ------------------------------------------------------------------- timers */

static const mgs_entry_t *find_function(const char *name)
{
    if (g_script && g_script->funcs)
        for (const mgs_entry_t *e = g_script->funcs; e->name; e++)
            if (!strcmp(e->name, name)) return e;
    return NULL;
}

#if MG_SCRIPT_TIMERS
static struct { const char *fn; uint32_t left, every; uint8_t repeat, active; } g_timers[MG_SCRIPT_TIMERS];

mgs_val mgs_timer(mgs_val ms, int repeat, mgs_val function)
{
    const char *name = str_of(function);
    if (ms < 0 || !name) return soft("timer: needs a time and a function name");
    for (int i = 0; i < MG_SCRIPT_TIMERS; i++) {
        if (g_timers[i].active) continue;
        g_timers[i].fn = name;
        g_timers[i].left = g_timers[i].every = (uint32_t)ms;
        g_timers[i].repeat = (uint8_t)repeat;
        g_timers[i].active = 1;
        return i + 1;
    }
    return soft("timer: no free timer");
}

mgs_val mgs_cancel(mgs_val t)
{
    if (t < 1 || t > MG_SCRIPT_TIMERS || !g_timers[t - 1].active) return 0;
    g_timers[t - 1].active = 0;
    return 1;
}

static void call_entry(const mgs_entry_t *e, mgs_val a, mgs_val b);

void mgs_tick(uint32_t ms)
{
    for (int i = 0; i < MG_SCRIPT_TIMERS; i++) {
        const mgs_entry_t *e;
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
mgs_val mgs_timer(mgs_val ms, int repeat, mgs_val function) { (void)ms; (void)repeat; (void)function; return soft("timer: timers are turned off in config.h"); }
mgs_val mgs_cancel(mgs_val t) { (void)t; return 0; }
void mgs_tick(uint32_t ms) { (void)ms; }
#endif

/* ------------------------------------------------------------------ running */

typedef struct { const mgs_entry_t *entry; mgs_val a, b; } call_t;

static void call_thunk(void *p)
{
    const call_t *c = (const call_t *)p;
    c->entry->fn(c->a, c->b);
}

static void call_entry(const mgs_entry_t *e, mgs_val a, mgs_val b)
{
    call_t c;
    c.entry = e;
    c.a = a;
    c.b = b;
    run_guarded(call_thunk, &c);
}

static void init_thunk(void *p)
{
    (void)p;
    g_script->init();
}

#if MG_SCRIPT_ON
static void on_reset(void);
#endif

void mgs_load(const mgs_script_t *script)
{
    g_script = script;
    g_collect = false;
    g_text_len = 0;
    g_line_len = 0;
#if MG_SCRIPT_TIMERS
    memset(g_timers, 0, sizeof g_timers);
#endif
#if MG_SCRIPT_ON
    on_reset();
#endif
    if (script && script->init) run_guarded(init_thunk, NULL);
}

void mgs_dispatch(const char *function, mgs_val element, mgs_val event)
{
    const mgs_entry_t *e = find_function(function);
    if (!e || e->params != 2 || !e->fn) { emit("handler: the function must exist, and take 2 parameters"); return; }
    call_entry(e, element, event);
}

/* ---------------------------------------------------------------------- store */

#if MG_SCRIPT_STORE
/* The numbers live in your storage, so nothing is cached here. A write reaches ui_store_set() at once,
 * and every read calls ui_store_get(), as in the runtime. A missing key reads 0. */
mgs_val mgs_store_get(const char *key)
{
    int32_t v = 0;
    return ui_store_get(key, &v) ? (mgs_val)v : 0;
}

mgs_val mgs_store_set(const char *key, mgs_val value)
{
    if (str_of(value)) return hard("store: a store holds numbers, not text");
    if (!ui_store_set(key, (int32_t)value)) return hard("store: can't write the key");
    return 0;
}

mgs_val mgs_store_get_or(mgs_val key, mgs_val fallback)
{
    const char *k = str_of(key);
    int32_t v = 0;
    if (!k) return hard("store: the key must be text");
    return ui_store_get(k, &v) ? (mgs_val)v : fallback;
}
#else
mgs_val mgs_store_get(const char *key) { (void)key; return hard("store: the store is turned off in config.h"); }
mgs_val mgs_store_set(const char *key, mgs_val value) { (void)key; (void)value; return hard("store: the store is turned off in config.h"); }
mgs_val mgs_store_get_or(mgs_val key, mgs_val fallback) { (void)key; (void)fallback; return hard("store: the store is turned off in config.h"); }
#endif

/* ----------------------------------------------------------------------- on */

#if MG_SCRIPT_ON
/* An element has one callback, and the callback that ui.c set may handle the events that `on`
 * leaves alone. Each record keeps that callback, and the script function for each event that `on`
 * replaced. Another `on` for the same event replaces the function, as it does in the runtime. */
typedef struct { mg_obj_t *obj; mg_event_cb_t prev; void *prev_user; const char *fn[3]; } on_rec_t;
static on_rec_t g_on[MG_SCRIPT_ON];
static int g_on_used;

static void on_reset(void)
{
    memset(g_on, 0, sizeof g_on);
    g_on_used = 0;
}

static void on_dispatch(mg_obj_t *obj, mg_event_t ev, void *user)
{
    const on_rec_t *r = (const on_rec_t *)user;
    if ((int)ev >= 0 && (int)ev < 3 && r->fn[(int)ev]) { mgs_dispatch(r->fn[(int)ev], (mgs_val)obj, (mgs_val)ev); return; }
    if (r->prev) r->prev(obj, ev, r->prev_user);
}

mgs_val mgs_on(mgs_val element, int event, const char *function)
{
    mg_obj_t *o = obj_for(element);
    on_rec_t *r = NULL;
    if (!o) return hard("on: no such element");
    if (event < 0 || event > 2) return hard("on: the event must be click, change, or submit");
    if (o->cb == on_dispatch) {
        r = (on_rec_t *)o->user;
    } else {
        for (int i = 0; i < g_on_used && !r; i++)
            if (!g_on[i].obj) r = &g_on[i];           /* a record that an element took with it */
        if (!r) {
            if (g_on_used >= MG_SCRIPT_ON) return hard("on: no free handler");
            r = &g_on[g_on_used++];
        }
        r->obj = o;
        r->prev = o->cb;
        r->prev_user = o->user;
        r->fn[0] = r->fn[1] = r->fn[2] = NULL;
        mg_obj_set_callback(o, on_dispatch, r);
    }
    r->fn[event] = function;
    return 0;
}
#else
mgs_val mgs_on(mgs_val element, int event, const char *function) { (void)element; (void)event; (void)function; return hard("on: handlers are turned off in config.h"); }
#endif

/* ------------------------------------------------------- add, append, remove */

#if MG_SCRIPT_DYN
/* Forgets an element and everything under it, before it goes: the script's ids, and the records
 * of `on`. A runtime that deletes an element forgets its ids too, and a new element can take the
 * same memory, so a pointer that stays would name the wrong element. */
static void forget(mg_obj_t *o)
{
    for (mg_obj_t *c = o->child; c; c = c->next) forget(c);
    if (g_script && g_script->ids)
        for (const mgs_id_t *e = g_script->ids; e->id; e++)
            if (*e->obj == o) *e->obj = NULL;
#if MG_SCRIPT_ON
    for (int i = 0; i < g_on_used; i++)
        if (g_on[i].obj == o) memset(&g_on[i], 0, sizeof g_on[i]);
#endif
}

static bool removable(const mg_obj_t *o)
{
    return o && o->parent && o->parent != mg_screen();      /* a screen's root goes when the screen does */
}

mgs_val mgs_add(mgs_val element, mgs_template_t build)
{
    mg_obj_t *o = obj_for(element);
    if (!o) return hard("script: no such element or member");
    return build(o) ? 1 : 0;
}

mgs_val mgs_append(mgs_val id, mgs_template_t build)
{
    const char *name = str_of(id);
    mg_obj_t *parent = NULL;
    if (!name) return soft("append: needs an id and XML text");
    if (*name) {
        parent = obj_for(mgs_find(id));
        if (!parent) return soft("append: the XML or the parent is wrong");
    }
    return build(parent) ? 1 : soft("append: the XML or the parent is wrong");
}

mgs_val mgs_remove(mgs_val element)
{
    mg_obj_t *o = obj_for(element);
    if (!removable(o)) return 0;
    forget(o);
    mg_obj_delete(o);
    return 1;
}

mgs_val mgs_clear(mgs_val element)
{
    mg_obj_t *o = obj_for(element), *c, *next;
    if (!o) return hard("script: no such element or member");
    for (c = o->child; c; c = next) {
        next = c->next;
        forget(c);
        mg_obj_delete(c);
    }
    return 0;
}
#else
mgs_val mgs_add(mgs_val element, mgs_template_t build) { (void)element; (void)build; return soft("add: adding elements is turned off in config.h"); }
mgs_val mgs_append(mgs_val id, mgs_template_t build) { (void)id; (void)build; return soft("append: adding elements is turned off in config.h"); }
mgs_val mgs_remove(mgs_val element) { (void)element; return soft("remove: removing elements is turned off in config.h"); }
mgs_val mgs_clear(mgs_val element) { (void)element; return soft("clear: removing elements is turned off in config.h"); }
#endif

/* -------------------------------------------------------------- navigation */

mgs_val mgs_navigate(mgs_val page)
{
#if MG_SCRIPT_NAV
    const char *name = str_of(page);
    if (!name || !name[0]) return soft("navigate: needs a page name");
    ui_navigate_request(name);
    return 1;
#else
    (void)page;
    return soft("navigate: navigation is turned off in config.h");
#endif
}

mgs_val mgs_back(void)
{
#if MG_SCRIPT_NAV
    ui_navigate_request("");
    return 1;
#else
    return soft("back: navigation is turned off in config.h");
#endif
}
