/* SPDX-License-Identifier: Apache-2.0 */
/* ---- the screens */

typedef struct {
    const char *name;
    bool (*create)(void);
    void (*destroy)(void);
    mui_obj_t **root;
#if UI_MUIS
    uint8_t number;                  /* of the screen in muis_scripts.c, or 0 */
    const ui_element_t *elements;
#endif
} ui_screen_t;

static const ui_screen_t k_screens[] = {
