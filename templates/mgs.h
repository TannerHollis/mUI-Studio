/* mgs: the support layer for scripts that mgui Studio turned into C.
 *
 * Generated code calls these functions. You don't call them yourself, except
 * for mgs_tick(), which drives timers, and the two hooks at the end. */
#ifndef MGS_H
#define MGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mgui/mgui.h"
#include "config.h"

/* Defaults for what config.h leaves out. */
#ifndef MG_SCRIPT_FLOAT
#define MG_SCRIPT_FLOAT 0       /* 1: numbers are doubles, as in the interpreter. 0: 32-bit integers. */
#endif
#ifndef MG_SCRIPT_ARENA
#define MG_SCRIPT_ARENA 512     /* Bytes for the text that one handler builds. */
#endif
#ifndef MG_SCRIPT_STRVAR
#define MG_SCRIPT_STRVAR 48     /* The longest text that a global variable keeps. */
#endif
#ifndef MG_SCRIPT_TIMERS
#define MG_SCRIPT_TIMERS 0      /* The number of timers. 0 leaves timers out. */
#endif
#ifndef MG_SCRIPT_NAV
#define MG_SCRIPT_NAV 0         /* 1 when scripts use navigate() and back(). */
#endif

#if MG_SCRIPT_FLOAT
typedef double mgs_num_t;
#else
typedef int32_t mgs_num_t;
#endif

enum { MGS_UNDEF, MGS_NULL, MGS_NUM, MGS_STR, MGS_BOOL };

typedef struct {
    uint8_t t;
    mgs_num_t n;                /* a number, or 0 or 1 for a boolean */
    const char *s;
} mgs_val_t;

typedef void (*mgs_fn_t)(mgs_val_t id, mgs_val_t event);
typedef struct { const char *name; mgs_fn_t fn; } mgs_entry_t;
typedef struct { const char *id; mg_obj_t **obj; } mgs_id_t;

static inline mgs_val_t mgs_undef(void) { mgs_val_t v = { MGS_UNDEF, 0, 0 }; return v; }
static inline mgs_val_t mgs_null(void) { mgs_val_t v = { MGS_NULL, 0, 0 }; return v; }
static inline mgs_val_t mgs_num(mgs_num_t n) { mgs_val_t v = { MGS_NUM, n, 0 }; return v; }
static inline mgs_val_t mgs_str(const char *s) { mgs_val_t v = { MGS_STR, 0, s }; return v; }
static inline mgs_val_t mgs_bool(int b) { mgs_val_t v = { MGS_BOOL, b ? 1 : 0, 0 }; return v; }

/* Operators */
int mgs_truthy(mgs_val_t v);
mgs_val_t mgs_add(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_sub(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_mul(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_div(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_mod(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_and(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_or(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_xor(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_shl(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_shr(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_ushr(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_lt(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_le(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_gt(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_ge(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_seq(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_sne(mgs_val_t a, mgs_val_t b);
mgs_val_t mgs_neg(mgs_val_t a);
mgs_val_t mgs_pos(mgs_val_t a);
mgs_val_t mgs_not(mgs_val_t a);
mgs_val_t mgs_bnot(mgs_val_t a);
mgs_val_t mgs_typeof(mgs_val_t a);

/* Variables and text */
void mgs_store(mgs_val_t *dst, char *buffer, size_t capacity, mgs_val_t value);
const char *mgs_text(mgs_val_t v);          /* the value as text, built in the arena */
mgs_val_t mgs_tostr(mgs_val_t v);

/* The functions that scripts call */
mgs_val_t mgs_get(mgs_val_t id, mgs_val_t property);
mgs_val_t mgs_set(mgs_val_t id, mgs_val_t property, mgs_val_t value);
mgs_val_t mgs_log(mgs_val_t text);
mgs_val_t mgs_timer(mgs_val_t ms, int repeat, mgs_fn_t fn);
mgs_val_t mgs_cancel(mgs_val_t timer);
mgs_val_t mgs_animate(mgs_val_t id, mgs_val_t property, mgs_val_t to, mgs_val_t ms, mgs_val_t ease);
mgs_val_t mgs_navigate(mgs_val_t page);
mgs_val_t mgs_back(void);

/* ----------------------------------------------------------------- your side */

/* Tells scripts which elements exist. ui.c calls it each time a screen loads. */
void mgs_set_ids(const mgs_id_t *ids);

/* Runs a script function or a screen's init function. An error stops it, as it
 * does in the interpreter, and goes to the log. */
void mgs_run(mgs_fn_t fn, mgs_val_t id, mgs_val_t event);
void mgs_run_init(void (*init)(void));

/* Call once per loop with the milliseconds since the last call. */
void mgs_tick(uint32_t ms);
void mgs_timers_reset(void);

/* Page changes that scripts asked for. ui_tick() consumes them. Returns the
 * page name, "" for back, or NULL if there is no request. */
const char *mgs_take_navigation(void);

/* Optional. Where log() and script errors go. */
void mgs_set_log(void (*log)(const char *text));

#endif
