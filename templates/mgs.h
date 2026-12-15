/* mgs: the support layer for scripts that mgui Studio turned into C.
 *
 * Generated code calls these functions. You don't call them yourself, except
 * for mgs_tick(), which drives timers, and the optional log hook at the end.
 *
 * Every value is an integer, as it is in the runtime's script language. A
 * string is the address of its text, and an element is the address of its
 * object. mgs.c checks each address before it uses it. */
#ifndef MGS_H
#define MGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mgui/mgui.h"
#include "config.h"

/* Defaults for what config.h leaves out. */
#ifndef MG_SCRIPT_TEXT
#define MG_SCRIPT_TEXT 96       /* Bytes for the text that begin() collects, and for a text that a script reads. */
#endif
#ifndef MG_SCRIPT_TIMERS
#define MG_SCRIPT_TIMERS 0      /* The number of timers. 0 leaves timers out. */
#endif
#ifndef MG_SCRIPT_NAV
#define MG_SCRIPT_NAV 0         /* 1 when scripts use navigate() and back(). */
#endif

#ifndef MG_SCRIPT_STORE
#define MG_SCRIPT_STORE 0       /* 1 when scripts use `store`. You then write ui_store_get() and ui_store_set(). */
#endif
#ifndef MG_SCRIPT_BINDS
#define MG_SCRIPT_BINDS 0       /* The number of bindings that can be live at once. 0 leaves `bind` out. */
#endif
#ifndef MG_SCRIPT_WATCH
#define MG_SCRIPT_WATCH 0       /* The number of elements that bindings watch for changes from the user. */
#endif
#ifndef MG_SCRIPT_DYN
#define MG_SCRIPT_DYN 0         /* 1 when scripts use add(), append(), remove(), or clear(). 0 leaves them out. */
#endif
#ifndef MG_SCRIPT_ON
#define MG_SCRIPT_ON 0          /* The number of elements that scripts attach handlers to with `on`. 0 leaves `on` out. */
#endif

typedef intptr_t mgs_val;

typedef void (*mgs_fn_t)(mgs_val a, mgs_val b);
typedef struct { const char *name; int params; mgs_fn_t fn; } mgs_entry_t;
typedef struct { const char *id; mg_obj_t **obj; } mgs_id_t;

/* One screen's script. Generated code defines one for each screen. */
typedef struct {
    const char *pool;               /* the text of every string literal, each ending in a zero */
    size_t pool_size;
    const mgs_entry_t *funcs;       /* the script's functions, ending in a zero entry */
    const mgs_id_t *ids;            /* the screen's elements, ending in a zero entry */
    void (*init)(void);             /* the statements outside any function */
} mgs_script_t;


/* Operators that C leaves open. A division by zero stops the script. */
mgs_val mgs_div(mgs_val a, mgs_val b);
mgs_val mgs_mod(mgs_val a, mgs_val b);
mgs_val mgs_shl(mgs_val a, mgs_val b);
mgs_val mgs_shr(mgs_val a, mgs_val b);

/* Arrays. The first place holds the length, and an index outside the array stops the script. */
void mgs_ainit(mgs_val *a, int length);
mgs_val mgs_aget(const mgs_val *a, mgs_val index);
void mgs_aset(mgs_val *a, mgs_val index, mgs_val value);

/* Elements */
mgs_val mgs_elem(const char *id);
mgs_val mgs_mget(mgs_val element, const char *member);
mgs_val mgs_mset(mgs_val element, const char *member, mgs_val value);
mgs_val mgs_method(mgs_val element, const char *method, int count, const mgs_val *args);
/* add() and append() call a function that Studio generated for the template. It returns false, and leaves no
 * element behind, when it can't build the elements. A NULL parent means the screen's root. */
typedef bool (*mgs_template_t)(mg_obj_t *parent);
mgs_val mgs_add(mgs_val element, mgs_template_t build);              /* `element.add("<xml>")` */
mgs_val mgs_append(mgs_val id, mgs_template_t build);                /* `append("id", "<xml>")` */
mgs_val mgs_remove(mgs_val element);                                 /* `remove(element)` and `element.remove()` */
mgs_val mgs_clear(mgs_val element);                                  /* `element.clear()` */
/* bind: `bind el.member = expression` keeps the expression in a function, and calls it again when something it
 * reads changes. `reads_variables` is 1 when the expression reads a variable, an array, the store, or calls a function. */
typedef mgs_val (*mgs_bindfn_t)(void);
mgs_val mgs_bind(mgs_val element, const char *member, mgs_bindfn_t expression, int reads_variables);
mgs_val mgs_on(mgs_val element, int event, const char *function);   /* `on element.event {...}` */
mgs_val mgs_store_get(const char *key);                          /* store.key */
mgs_val mgs_store_set(const char *key, mgs_val value);              /* store.key = value */
mgs_val mgs_store_get_or(mgs_val key, mgs_val fallback);            /* store.get("key", fallback) */

/* The functions that scripts call */
mgs_val mgs_get(mgs_val element, mgs_val property);
mgs_val mgs_set(mgs_val element, mgs_val property, mgs_val value);
mgs_val mgs_find(mgs_val id);
mgs_val mgs_begin(void);
mgs_val mgs_text(void);
mgs_val mgs_log(mgs_val value);
mgs_val mgs_animate(mgs_val element, mgs_val property, mgs_val to, mgs_val ms);
mgs_val mgs_navigate(mgs_val page);
mgs_val mgs_back(void);
mgs_val mgs_timer(mgs_val ms, int repeat, mgs_val function);
mgs_val mgs_cancel(mgs_val timer);
const char *mgs_argtext(mgs_val value);     /* a value as the text that call() passes to a C function */

/* print */
void mgs_pstr(const char *text);
void mgs_pnum(mgs_val value);
void mgs_pnl(void);

/* ----------------------------------------------------------------- your side */

/* Makes `script` the script of the screen that is open, and runs its init
 * function. ui.c calls it each time a screen loads. Pass NULL for a screen
 * without a script. */
void mgs_load(const mgs_script_t *script);

/* Runs the script function that a handler names, with the element and the event. */
void mgs_dispatch(const char *function, mgs_val element, mgs_val event);

/* Call once per loop with the milliseconds since the last call. */
void mgs_tick(uint32_t ms);

/* Runs the bindings that something marked. ui_tick() calls it after the timers and a change of screen. */
void mgs_bind_run(void);

/* Tells the bindings that `obj` changed. NULL means that anything may have changed. Call it after C code sets a value that a binding
 * reads, because the library's setters are quiet. Call it with NULL after C code changes the store or removes an element. It has the
 * name and the meaning that it has in the runtime, so the same firmware code works with both. */
void mg_rt_changed(mg_obj_t *obj);

/* Asks ui.c to open a screen, or go back when the name is empty. ui.c defines it. */
void ui_navigate_request(const char *name);

#if MG_SCRIPT_STORE
/* Where `store` keeps its numbers. You write both, over flash, EEPROM, or a file.
 * ui_store_get() returns false when the key isn't there, and ui_store_set() returns
 * false when it can't write. A key has at most 23 characters. */
bool ui_store_get(const char *key, int32_t *value);
bool ui_store_set(const char *key, int32_t value);
#endif

/* Optional. Where log() and script errors go. */
void mgs_set_log(void (*log)(const char *text));

#endif
