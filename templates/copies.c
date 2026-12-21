/* SPDX-License-Identifier: Apache-2.0 */
/* ---- the copies of templates */

#ifndef UI_COPIES
#define UI_COPIES 32            /* Copies on a screen at one time. */
#endif

typedef struct { mui_obj_t *root; int number; const char *const *names; mui_obj_t *parts[%1]; } ui_copy_t;
static ui_copy_t g_copies[UI_COPIES];
static int g_number;

static ui_copy_t *ui_copy_slot(void)
{
    for (int i = 0; i < UI_COPIES; i++)
        if (!g_copies[i].root || !mui_obj_valid(g_copies[i].root)) return &g_copies[i];
    return NULL;
}

/* The copy that `o` is in, or is */
static const ui_copy_t *ui_copy_around(const mui_obj_t *o)
{
    for (; o; o = o->parent)
        for (int i = 0; i < UI_COPIES; i++)
            if (g_copies[i].root == o) return &g_copies[i];
    return NULL;
}

%2/* Forgets the copies and parts that are about to go: `gone`, unless `keep`, and all that it holds. */
static void ui_copy_forget_one(mui_obj_t **p, const mui_obj_t *gone, bool keep)
{
    if (!*p || !mui_obj_valid(*p)) return;
    for (const mui_obj_t *o = keep ? (*p)->parent : *p; o; o = o->parent)
        if (o == gone) { *p = NULL; return; }
}

static void ui_copy_forget(const mui_obj_t *gone, bool keep)
{
    for (int i = 0; i < UI_COPIES; i++) {
        for (int k = 0; k < %1; k++) ui_copy_forget_one(&g_copies[i].parts[k], gone, keep);
        ui_copy_forget_one(&g_copies[i].root, gone, keep);
    }
}

mui_obj_t *ui_copy_of(mui_obj_t *o)
{
    const ui_copy_t *c = ui_copy_around(o);
    return c ? c->root : NULL;
}

mui_obj_t *ui_part(mui_obj_t *copy, const char *name)
{
    const ui_copy_t *c = ui_copy_around(copy);
    if (!c || c->root != copy || !name) return NULL;
    for (int k = 0; c->names[k]; k++)
        if (!strcmp(c->names[k], name)) return c->parts[k] && mui_obj_valid(c->parts[k]) ? c->parts[k] : NULL;
    return NULL;
}

