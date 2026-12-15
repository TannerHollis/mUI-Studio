/* mgs: the support layer for scripts that mgui Studio turned into C. */
#include "mgs.h"

#include <setjmp.h>
#include <string.h>

/* ------------------------------------------------------------------- state */

static char g_arena[MG_SCRIPT_ARENA];
static size_t g_used;
static jmp_buf *g_abort;
static void (*g_log)(const char *);
static const mgs_id_t *g_ids;

#if MG_SCRIPT_NAV
static char g_nav[24];
static bool g_nav_set;
#endif

void mgs_set_log(void (*log)(const char *text)) { g_log = log; }
void mgs_set_ids(const mgs_id_t *ids) { g_ids = ids; }

static void emit(const char *text)
{
    if (g_log) g_log(text);
}

/* A script error: log it, and stop the running function. */
static void fail(const char *message)
{
    emit(message);
    if (g_abort) longjmp(*g_abort, 1);
}

void mgs_run(mgs_fn_t fn, mgs_val_t id, mgs_val_t event)
{
    jmp_buf here;
    jmp_buf *outer = g_abort;
    g_abort = &here;
    if (!setjmp(here)) {
        if (!outer) g_used = 0;
        fn(id, event);
    }
    g_abort = outer;
}

void mgs_run_init(void (*init)(void))
{
    jmp_buf here;
    jmp_buf *outer = g_abort;
    g_abort = &here;
    if (!setjmp(here)) {
        if (!outer) g_used = 0;
        init();
    }
    g_abort = outer;
}

static char *arena_take(size_t n)
{
    if (g_used + n > sizeof g_arena) { fail("script: out of text memory"); return NULL; }
    char *p = g_arena + g_used;
    g_used += n;
    return p;
}

/* -------------------------------------------------------------- conversions */

static int is_num(mgs_val_t v) { return v.t == MGS_NUM; }

static int32_t to_i32(mgs_num_t n) { return (int32_t)n; }

const char *mgs_text(mgs_val_t v)
{
    switch (v.t) {
    case MGS_STR: return v.s ? v.s : "";
    case MGS_NUM: {
        char *p = arena_take(12);
        int32_t n = to_i32(v.n);
        char tmp[12];
        int i = 0, neg = n < 0;
        uint32_t u = neg ? 0u - (uint32_t)n : (uint32_t)n;
        do { tmp[i++] = (char)('0' + u % 10); u /= 10; } while (u);
        size_t o = 0;
        if (neg) p[o++] = '-';
        while (i) p[o++] = tmp[--i];
        p[o] = 0;
        return p;
    }
    case MGS_BOOL: return v.n ? "true" : "false";
    case MGS_NULL: return "null";
    default: return "undefined";
    }
}

mgs_val_t mgs_tostr(mgs_val_t v)
{
    if (v.t == MGS_UNDEF || v.t == MGS_NULL) fail("script: str() can't convert this value");
    return mgs_str(mgs_text(v));
}

int mgs_truthy(mgs_val_t v)
{
    switch (v.t) {
    case MGS_NUM: case MGS_BOOL: return v.n != 0;
    case MGS_STR: return v.s && v.s[0];
    default: return 0;
    }
}

void mgs_store(mgs_val_t *dst, char *buffer, size_t capacity, mgs_val_t v)
{
    if (v.t == MGS_STR) {
        size_t n = v.s ? strlen(v.s) : 0;
        if (n >= capacity) { emit("script: text too long for a variable"); n = capacity - 1; }
        if (v.s != buffer) memmove(buffer, v.s ? v.s : "", n);
        buffer[n] = 0;
        dst->t = MGS_STR;
        dst->n = 0;
        dst->s = buffer;
    } else {
        *dst = v;
    }
}

/* --------------------------------------------------------------- operators */

#define NUMOP(name, expr)                                                      \
    mgs_val_t name(mgs_val_t a, mgs_val_t b)                                   \
    {                                                                          \
        if (!is_num(a) || !is_num(b)) { fail("script: this operator needs numbers"); return mgs_undef(); } \
        return mgs_num(expr);                                                  \
    }

#if MG_SCRIPT_FLOAT
NUMOP(mgs_sub, a.n - b.n)
NUMOP(mgs_mul, a.n * b.n)
#else
NUMOP(mgs_sub, (mgs_num_t)((int64_t)a.n - b.n))
NUMOP(mgs_mul, (mgs_num_t)((int64_t)a.n * b.n))
#endif

mgs_val_t mgs_add(mgs_val_t a, mgs_val_t b)
{
    if (a.t == MGS_STR && b.t == MGS_STR) {
        size_t la = strlen(a.s), lb = strlen(b.s);
        char *p = arena_take(la + lb + 1);
        if (!p) return mgs_undef();
        memcpy(p, a.s, la);
        memcpy(p + la, b.s, lb + 1);
        return mgs_str(p);
    }
    if (is_num(a) && is_num(b)) {
#if MG_SCRIPT_FLOAT
        return mgs_num(a.n + b.n);
#else
        return mgs_num((mgs_num_t)((int64_t)a.n + b.n));
#endif
    }
    fail("script: can't add these values. Use str() to join a number to text");
    return mgs_undef();
}

mgs_val_t mgs_div(mgs_val_t a, mgs_val_t b)
{
    if (!is_num(a) || !is_num(b)) { fail("script: this operator needs numbers"); return mgs_undef(); }
#if !MG_SCRIPT_FLOAT
    if (b.n == 0) { fail("script: division by zero"); return mgs_undef(); }
#endif
    return mgs_num(a.n / b.n);
}

mgs_val_t mgs_mod(mgs_val_t a, mgs_val_t b)
{
    if (!is_num(a) || !is_num(b)) { fail("script: this operator needs numbers"); return mgs_undef(); }
    if (to_i32(b.n) == 0) { fail("script: division by zero"); return mgs_undef(); }
    return mgs_num((mgs_num_t)(to_i32(a.n) % to_i32(b.n)));
}

NUMOP(mgs_and, (mgs_num_t)(to_i32(a.n) & to_i32(b.n)))
NUMOP(mgs_or, (mgs_num_t)(to_i32(a.n) | to_i32(b.n)))
NUMOP(mgs_xor, (mgs_num_t)(to_i32(a.n) ^ to_i32(b.n)))
NUMOP(mgs_shl, (mgs_num_t)((uint32_t)to_i32(a.n) << (to_i32(b.n) & 31)))
NUMOP(mgs_shr, (mgs_num_t)(to_i32(a.n) >> (to_i32(b.n) & 31)))
NUMOP(mgs_ushr, (mgs_num_t)((uint32_t)to_i32(a.n) >> (to_i32(b.n) & 31)))

static int compare(mgs_val_t a, mgs_val_t b, int *ok)
{
    *ok = 1;
    if (is_num(a) && is_num(b)) return a.n < b.n ? -1 : a.n > b.n ? 1 : 0;
    if (a.t == MGS_STR && b.t == MGS_STR) return strcmp(a.s, b.s);
    *ok = 0;
    fail("script: can't compare these values");
    return 0;
}

#define CMPOP(name, test) \
    mgs_val_t name(mgs_val_t a, mgs_val_t b) { int ok; int c = compare(a, b, &ok); return mgs_bool(ok && (test)); }
CMPOP(mgs_lt, c < 0)
CMPOP(mgs_le, c <= 0)
CMPOP(mgs_gt, c > 0)
CMPOP(mgs_ge, c >= 0)

static int strict_equal(mgs_val_t a, mgs_val_t b)
{
    if (a.t != b.t) return 0;
    switch (a.t) {
    case MGS_NUM: case MGS_BOOL: return a.n == b.n;
    case MGS_STR: return !strcmp(a.s, b.s);
    default: return 1;
    }
}

mgs_val_t mgs_seq(mgs_val_t a, mgs_val_t b) { return mgs_bool(strict_equal(a, b)); }
mgs_val_t mgs_sne(mgs_val_t a, mgs_val_t b) { return mgs_bool(!strict_equal(a, b)); }

mgs_val_t mgs_neg(mgs_val_t a)
{
    if (!is_num(a)) { fail("script: this operator needs a number"); return mgs_undef(); }
    return mgs_num(-a.n);
}

mgs_val_t mgs_pos(mgs_val_t a)
{
    if (!is_num(a)) { fail("script: this operator needs a number"); return mgs_undef(); }
    return a;
}

mgs_val_t mgs_not(mgs_val_t a) { return mgs_bool(!mgs_truthy(a)); }

mgs_val_t mgs_bnot(mgs_val_t a)
{
    if (!is_num(a)) { fail("script: this operator needs a number"); return mgs_undef(); }
    return mgs_num((mgs_num_t)~to_i32(a.n));
}

mgs_val_t mgs_typeof(mgs_val_t a)
{
    switch (a.t) {
    case MGS_NUM: return mgs_str("number");
    case MGS_STR: return mgs_str("string");
    case MGS_BOOL: return mgs_str("boolean");
    case MGS_NULL: return mgs_str("object");
    default: return mgs_str("undefined");
    }
}

/* ---------------------------------------------------------------- elements */

static mg_obj_t *find(mgs_val_t id)
{
    if (id.t != MGS_STR) { fail("script: an element id must be text"); return NULL; }
    for (const mgs_id_t *e = g_ids; e && e->id; e++)
        if (!strcmp(e->id, id.s) && *e->obj) return *e->obj;
    {
        char *msg = arena_take(40 + strlen(id.s));
        if (msg) { strcpy(msg, "script: no element '"); strcat(msg, id.s); strcat(msg, "'"); fail(msg); }
    }
    return NULL;
}

static const char *prop_name(mgs_val_t p)
{
    if (p.t != MGS_STR) { fail("script: a property name must be text"); return ""; }
    return p.s;
}

mgs_val_t mgs_get(mgs_val_t id, mgs_val_t property)
{
    mg_obj_t *o = find(id);
    const char *n = prop_name(property);
    if (!o) return mgs_undef();
    if (!strcmp(n, "x")) return mgs_num(o->rect.x);
    if (!strcmp(n, "y")) return mgs_num(o->rect.y);
    if (!strcmp(n, "w")) return mgs_num(o->rect.w);
    if (!strcmp(n, "h")) return mgs_num(o->rect.h);
    if (!strcmp(n, "hidden")) return mgs_bool((o->flags & MG_F_HIDDEN) != 0);
    if (!strcmp(n, "enabled")) return mgs_bool(!(o->flags & MG_F_DISABLED));
    if (!strcmp(n, "text")) {
        const char *t = NULL;
#if MG_USE_LABEL
        if (mg_is_label(o)) t = mg_label_text(o);
#endif
#if MG_USE_TEXTFIELD
        if (mg_is_textfield(o)) t = mg_textfield_text(o);
#endif
        if (t) return mgs_str(t);
    }
#if MG_USE_CHECKBOX
    if (!strcmp(n, "checked") && mg_is_checkbox(o)) return mgs_bool(mg_checkbox_checked(o));
#endif
#if MG_USE_TOGGLE
    if (!strcmp(n, "checked") && mg_is_toggle(o)) return mgs_bool(mg_toggle_on(o));
#endif
#if MG_USE_SLIDER
    if (!strcmp(n, "value") && mg_is_slider(o)) return mgs_num(mg_slider_value(o));
#endif
    fail("script: this element doesn't have that property");
    return mgs_undef();
}

mgs_val_t mgs_set(mgs_val_t id, mgs_val_t property, mgs_val_t v)
{
    mg_obj_t *o = find(id);
    const char *n = prop_name(property);
    if (!o) return mgs_undef();
    if (v.t == MGS_STR) {
        if (!strcmp(n, "text")) {
#if MG_USE_LABEL
            if (mg_is_label(o)) { mg_label_set_text(o, v.s); return mgs_undef(); }
#endif
#if MG_USE_BUTTON
            if (mg_is_button(o)) { mg_button_set_text(o, v.s); return mgs_undef(); }
#endif
#if MG_USE_TEXTFIELD
            if (mg_is_textfield(o)) { mg_textfield_set(o, v.s); return mgs_undef(); }
#endif
        }
        fail("script: this element can't take that text");
        return mgs_undef();
    }
    if (v.t != MGS_NUM && v.t != MGS_BOOL) { fail("script: bad value"); return mgs_undef(); }
    {
        const int32_t i = to_i32(v.n);
        if (!strcmp(n, "x")) { mg_obj_set_pos(o, (int16_t)i, o->rect.y); return mgs_undef(); }
        if (!strcmp(n, "y")) { mg_obj_set_pos(o, o->rect.x, (int16_t)i); return mgs_undef(); }
        if (!strcmp(n, "w")) { mg_obj_set_size(o, (int16_t)i, o->rect.h); return mgs_undef(); }
        if (!strcmp(n, "h")) { mg_obj_set_size(o, o->rect.w, (int16_t)i); return mgs_undef(); }
        if (!strcmp(n, "hidden")) { mg_obj_set_hidden(o, i != 0); return mgs_undef(); }
        if (!strcmp(n, "enabled")) { mg_obj_set_enabled(o, i != 0); return mgs_undef(); }
#if MG_CFG_OPACITY
        if (!strcmp(n, "opacity")) { mg_obj_set_opacity(o, (uint8_t)(i < 0 ? 0 : i > 255 ? 255 : i)); return mgs_undef(); }
#endif
        if (!strcmp(n, "checked")) {
#if MG_USE_CHECKBOX
            if (mg_is_checkbox(o)) { mg_checkbox_set(o, i != 0); return mgs_undef(); }
#endif
#if MG_USE_TOGGLE
            if (mg_is_toggle(o)) { mg_toggle_set(o, i != 0); return mgs_undef(); }
#endif
        } else if (!strcmp(n, "value")) {
#if MG_USE_SLIDER
            if (mg_is_slider(o)) { mg_slider_set(o, (int16_t)i); return mgs_undef(); }
#endif
#if MG_USE_PROGRESS
            if (mg_is_progress(o)) { mg_progress_set(o, (int16_t)i); return mgs_undef(); }
#endif
        }
    }
    fail("script: this element doesn't have that property");
    return mgs_undef();
}

mgs_val_t mgs_log(mgs_val_t text)
{
    emit(mgs_text(text));
    return mgs_undef();
}

mgs_val_t mgs_animate(mgs_val_t id, mgs_val_t property, mgs_val_t to, mgs_val_t ms, mgs_val_t ease)
{
#if MG_CFG_ANIM
    mg_obj_t *o = find(id);
    const char *n = prop_name(property);
    mg_prop_t p;
    mg_ease_t e = MG_EASE_OUT;
    if (!o) return mgs_undef();
    if (!is_num(to) || !is_num(ms)) { fail("script: animate() needs numbers"); return mgs_undef(); }
    if (!strcmp(n, "x")) p = MG_PROP_X;
    else if (!strcmp(n, "y")) p = MG_PROP_Y;
    else if (!strcmp(n, "w")) p = MG_PROP_WIDTH;
    else if (!strcmp(n, "h")) p = MG_PROP_HEIGHT;
    else if (!strcmp(n, "opacity")) p = MG_PROP_OPACITY;
    else { fail("script: can't animate that property"); return mgs_undef(); }
    if (ease.t == MGS_STR) {
        if (!strcmp(ease.s, "linear")) e = MG_EASE_LINEAR;
        else if (!strcmp(ease.s, "in")) e = MG_EASE_IN;
        else if (!strcmp(ease.s, "out")) e = MG_EASE_OUT;
        else if (!strcmp(ease.s, "inout")) e = MG_EASE_IN_OUT;
#if MG_CFG_EASING_EXTRA
        else if (!strcmp(ease.s, "overshoot")) e = MG_EASE_OVERSHOOT;
        else if (!strcmp(ease.s, "bounce")) e = MG_EASE_BOUNCE;
#endif
        else { fail("script: unknown easing"); return mgs_undef(); }
    }
    if (to_i32(ms.n) < 0 || to_i32(ms.n) > 65535) { fail("script: bad duration"); return mgs_undef(); }
    if (!mg_obj_animate(o, p, to_i32(to.n), (uint16_t)to_i32(ms.n), e)) fail("script: can't animate that");
#else
    (void)id; (void)property; (void)to; (void)ms; (void)ease;
    fail("script: animation is turned off in config.h");
#endif
    return mgs_undef();
}

/* ------------------------------------------------------------------ timers */

#if MG_SCRIPT_TIMERS
static struct { mgs_fn_t fn; uint32_t left, every; uint8_t repeat, active; } g_timers[MG_SCRIPT_TIMERS];

mgs_val_t mgs_timer(mgs_val_t ms, int repeat, mgs_fn_t fn)
{
    if (!is_num(ms) || to_i32(ms.n) < 0) { fail("script: a timer needs a time in milliseconds"); return mgs_undef(); }
    for (int i = 0; i < MG_SCRIPT_TIMERS; i++) {
        if (g_timers[i].active) continue;
        g_timers[i].fn = fn;
        g_timers[i].left = g_timers[i].every = (uint32_t)to_i32(ms.n);
        g_timers[i].repeat = (uint8_t)repeat;
        g_timers[i].active = 1;
        return mgs_num(i + 1);
    }
    fail("script: no free timer");
    return mgs_undef();
}

mgs_val_t mgs_cancel(mgs_val_t t)
{
    int i = is_num(t) ? to_i32(t.n) : 0;
    if (i < 1 || i > MG_SCRIPT_TIMERS || !g_timers[i - 1].active) return mgs_bool(0);
    g_timers[i - 1].active = 0;
    return mgs_bool(1);
}

void mgs_tick(uint32_t ms)
{
    for (int i = 0; i < MG_SCRIPT_TIMERS; i++) {
        if (!g_timers[i].active) continue;
        if (g_timers[i].left > ms) { g_timers[i].left -= ms; continue; }
        mgs_fn_t fn = g_timers[i].fn;
        if (g_timers[i].repeat) g_timers[i].left = g_timers[i].every ? g_timers[i].every : 1;
        else g_timers[i].active = 0;
        mgs_run(fn, mgs_undef(), mgs_undef());
    }
}

void mgs_timers_reset(void) { memset(g_timers, 0, sizeof g_timers); }
#else
mgs_val_t mgs_timer(mgs_val_t ms, int repeat, mgs_fn_t fn) { (void)ms; (void)repeat; (void)fn; fail("script: timers are turned off in config.h"); return mgs_undef(); }
mgs_val_t mgs_cancel(mgs_val_t t) { (void)t; return mgs_bool(0); }
void mgs_tick(uint32_t ms) { (void)ms; }
void mgs_timers_reset(void) {}
#endif

/* -------------------------------------------------------------- navigation */

#if MG_SCRIPT_NAV
mgs_val_t mgs_navigate(mgs_val_t page)
{
    if (page.t != MGS_STR || strlen(page.s) >= sizeof g_nav || !page.s[0]) { fail("script: navigate() needs a page name"); return mgs_undef(); }
    strcpy(g_nav, page.s);
    g_nav_set = true;
    return mgs_undef();
}

mgs_val_t mgs_back(void)
{
    g_nav[0] = 0;
    g_nav_set = true;
    return mgs_undef();
}

const char *mgs_take_navigation(void)
{
    if (!g_nav_set) return NULL;
    g_nav_set = false;
    return g_nav;
}
#else
mgs_val_t mgs_navigate(mgs_val_t page) { (void)page; fail("script: navigation is turned off in config.h"); return mgs_undef(); }
mgs_val_t mgs_back(void) { fail("script: navigation is turned off in config.h"); return mgs_undef(); }
const char *mgs_take_navigation(void) { return NULL; }
#endif
