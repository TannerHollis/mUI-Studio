/* SPDX-License-Identifier: Apache-2.0 */
    n = (n + 7) & ~(size_t)7;
    for (link = &a->free; *link; link = &(*link)->h.next)
        if ((*link)->h.size >= n) {
            ui_block_t *b = *link;
            *link = b->h.next;
            return b + 1;
        }
    if (a->used + sizeof(ui_block_t) + n > a->size) return NULL;
    {
        ui_block_t *b = (ui_block_t *)(a->mem + a->used);
        a->used += sizeof(ui_block_t) + n;
        b->h.size = n;
        return b + 1;
    }
}

static void ui_release(void *p, uint8_t kind, void *ctx)
{
    ui_arena_t *a = kind < 4 ? &g_arena[kind] : NULL;
    (void)ctx;
    if (!p) return;
    if (!a || !a->mem) {
