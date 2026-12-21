/* SPDX-License-Identifier: Apache-2.0 */
static mui_obj_t *ui_copy_element(const char *id)
{
    int number = 0;
    const char *p = id + 1;
    while (*p >= '0' && *p <= '9') number = number * 10 + (*p++ - '0');
    for (int i = 0; i < UI_COPIES; i++) {
        const ui_copy_t *c = &g_copies[i];
        if (c->number != number || !c->root || !mui_obj_valid(c->root)) continue;
        if (!*p) return c->root;
        for (int k = 0; *p == '.' && c->names[k]; k++)
            if (!strcmp(c->names[k], p + 1)) return c->parts[k] && mui_obj_valid(c->parts[k]) ? c->parts[k] : NULL;
    }
    return NULL;
}

/* The id of `o` if a copy holds it: `part` is the name that the template gives it. Else `part`. */
static const char *ui_copy_id(const mui_obj_t *o, const char *part, char id[32])
{
    const ui_copy_t *c = ui_copy_around(o);
    if (!c) return part;
    char digits[5];
    int n = 0, d = 0, number = c->number;
    do digits[d++] = (char)('0' + number % 10); while ((number /= 10) != 0);
    id[n++] = '#';
    while (d) id[n++] = digits[--d];
    if (o != c->root && part[0]) {
        id[n++] = '.';
        while (*part && n < 31) id[n++] = *part++;
    }
    id[n] = 0;
    return id;
}

