/* muis: the support layer for scripts that mUI Studio turned into C.
 *
 * Generated code calls these functions. You don't call them yourself, except
 * for muis_tick(), which drives timers, and the optional log hook at the end.
 *
 * Every value is an integer, as it is in the runtime's script language. A
 * string is the address of its text, and an element is the address of its
 * object. muis.c checks each address before it uses it. */
#ifndef MUIS_H
#define MUIS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mui/mui.h"
#include "config.h"

/* Defaults for what config.h leaves out. */
#ifndef MUI_SCRIPT_TEXT
#define MUI_SCRIPT_TEXT 96      /* Bytes for the text that begin() collects, and for a text that a script reads. */
#endif
#ifndef MUI_SCRIPT_TIMERS
#define MUI_SCRIPT_TIMERS 0     /* The number of timers. 0 leaves timers out. */
#endif
#ifndef MUI_SCRIPT_NAV
#define MUI_SCRIPT_NAV 0        /* 1 when scripts use navigate() and back(). */
#endif

#ifndef MUI_SCRIPT_STORE
#define MUI_SCRIPT_STORE 0      /* 1 when scripts use `store`. You then write ui_store_get() and ui_store_set(). */
#endif
#ifndef MUI_SCRIPT_BINDS
#define MUI_SCRIPT_BINDS 0      /* The number of bindings that can be live at once. 0 leaves `bind` out. */
#endif
#ifndef MUI_SCRIPT_WATCH
#define MUI_SCRIPT_WATCH 0      /* The number of elements that bindings watch for changes from the user. */
#endif
#ifndef MUI_SCRIPT_DYN
#define MUI_SCRIPT_DYN 0        /* 1 when scripts use add(), append(), remove(), or clear(). 0 leaves them out. */
#endif
#ifndef MUI_SCRIPT_ON
#define MUI_SCRIPT_ON 0         /* The number of elements that scripts attach handlers to with `on`. 0 leaves `on` out. */
#endif

typedef intptr_t muis_val;

typedef void (*muis_fn_t)(muis_val a, muis_val b);
typedef struct { const char *name; int params; muis_fn_t fn; } muis_entry_t;
typedef struct { const char *id; mui_obj_t **obj; } muis_id_t;

/* One screen's script. Generated code defines one for each screen. */
typedef struct {
    const char *pool;               /* the text of every string literal, each ending in a zero */
    size_t pool_size;
    const muis_entry_t *funcs;      /* the script's functions, ending in a zero entry */
    const muis_id_t *ids;           /* the screen's elements, ending in a zero entry */
    void (*init)(void);             /* the statements outside any function */
} muis_script_t;


/* Operators that C leaves open. A division by zero stops the script. */
muis_val muis_div(muis_val a, muis_val b);
muis_val muis_mod(muis_val a, muis_val b);
muis_val muis_shl(muis_val a, muis_val b);
muis_val muis_shr(muis_val a, muis_val b);

/* Arrays. The first place holds the length, and an index outside the array stops the script. */
void muis_ainit(muis_val *a, int length);
muis_val muis_aget(const muis_val *a, muis_val index);
void muis_aset(muis_val *a, muis_val index, muis_val value);

/* Elements */
muis_val muis_elem(const char *id);
muis_val muis_mget(muis_val element, const char *member);
muis_val muis_mset(muis_val element, const char *member, muis_val value);
muis_val muis_method(muis_val element, const char *method, int count, const muis_val *args);
/* add() and append() call a function that Studio generated for the template. It returns false, and leaves no
 * element behind, when it can't build the elements. A NULL parent means the screen's root. */
typedef bool (*muis_template_t)(mui_obj_t *parent);
muis_val muis_add(muis_val element, muis_template_t build);          /* `element.add("<markup>")` */
muis_val muis_append(muis_val id, muis_template_t build);            /* `append("id", "<markup>")` */
muis_val muis_remove(muis_val element);                              /* `remove(element)` and `element.remove()` */
muis_val muis_clear(muis_val element);                               /* `element.clear()` */
/* bind: `bind el.member = expression` keeps the expression in a function, and calls it again when something it
 * reads changes. `reads_variables` is 1 when the expression reads a variable, an array, the store, or calls a function. */
typedef muis_val (*muis_bindfn_t)(void);
muis_val muis_bind(muis_val element, const char *member, muis_bindfn_t expression, int reads_variables);
muis_val muis_on(muis_val element, int event, const char *function); /* `on element.event {...}` */
muis_val muis_store_get(const char *key);                        /* store.key */
muis_val muis_store_set(const char *key, muis_val value);           /* store.key = value */
muis_val muis_store_get_or(muis_val key, muis_val fallback);        /* store.get("key", fallback) */

/* The functions that scripts call */
muis_val muis_get(muis_val element, muis_val property);
muis_val muis_set(muis_val element, muis_val property, muis_val value);
muis_val muis_find(muis_val id);
muis_val muis_begin(void);
muis_val muis_text(void);
muis_val muis_log(muis_val value);
muis_val muis_animate(muis_val element, muis_val property, muis_val to, muis_val ms);
muis_val muis_navigate(muis_val page);
muis_val muis_back(void);
muis_val muis_timer(muis_val ms, int repeat, muis_val function);
muis_val muis_cancel(muis_val timer);
const char *muis_argtext(muis_val value);   /* a value as the text that call() passes to a C function */

/* print */
void muis_pstr(const char *text);
void muis_pnum(muis_val value);
void muis_pnl(void);

/* ----------------------------------------------------------------- your side */

/* Makes `script` the script of the screen that is open, and runs its init
 * function. ui.c calls it each time a screen loads. Pass NULL for a screen
 * without a script. */
void muis_load(const muis_script_t *script);

/* Runs the script function that a handler names, with the element and the event. */
void muis_dispatch(const char *function, muis_val element, muis_val event);

/* Call once per loop with the milliseconds since the last call. */
void muis_tick(uint32_t ms);

/* Runs the bindings that something marked. ui_tick() calls it after the timers and a change of screen. */
void muis_bind_run(void);

/* Tells the bindings that `obj` changed. NULL means that anything may have changed. Call it after C code sets a value that a binding
 * reads, because the library's setters are quiet. Call it with NULL after C code changes the store or removes an element. It has the
 * name and the meaning that it has in the runtime, so the same firmware code works with both. */
void mui_rt_changed(mui_obj_t *obj);

/* Asks ui.c to open a screen, or go back when the name is empty. ui.c defines it. */
void ui_navigate_request(const char *name);

#if MUI_SCRIPT_STORE
/* Where `store` keeps its numbers. You write both, over flash, EEPROM, or a file.
 * ui_store_get() returns false when the key isn't there, and ui_store_set() returns
 * false when it can't write. A key has at most 23 characters. */
bool ui_store_get(const char *key, int32_t *value);
bool ui_store_set(const char *key, int32_t value);
#endif

/* Optional. Where log() and script errors go. */
void muis_set_log(void (*log)(const char *text));

#endif
