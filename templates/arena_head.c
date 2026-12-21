/* SPDX-License-Identifier: Apache-2.0 */
/* The static features: each kind of memory has a block of its own that is fixed when you build (its size is in
 * config.h). A block has a header of 8 bytes that keeps its size, and a freed block waits in a list to be used again. */
typedef union ui_block { struct { size_t size; union ui_block *next; } h; uint64_t align; } ui_block_t;
typedef struct { uint8_t *mem; size_t size, used; ui_block_t *free; } ui_arena_t;

static ui_arena_t g_arena[4];     /* by kind: MUI_MEM_SCREEN, IMAGE, DISPLAY, STORAGE. mem is NULL for a kind that is allocated */
