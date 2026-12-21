// SPDX-License-Identifier: GPL-3.0-only
/* Clicks the button of the exported screen, and checks the copy of the template and its parts. */
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_port.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

void muis_print(const char *text) { printf("%s\n", text); }

static void click(mui_obj_t *o)
{
    mui_emit(o, MUI_EV_CLICKED);
    ui_tick(20);
}

int main(void)
{
    static mui_display_t d;
    ui_port_display(&d);
    CHECK(ui_init(&d));
    CHECK(!ui_main_list->child);
    click(ui_main_go);
    mui_obj_t *row = ui_main_list->child;
    CHECK(row && !row->next);
    CHECK(row->child && mui_is_label(row->child) && !strcmp(mui_label_text(row->child), "hot"));
    mui_obj_t *del = row->child->next;
    CHECK(del && mui_is_button(del));
    click(del);                             /* the button of the copy removes it */
    CHECK(!ui_main_list->child);
    printf("ok\n");
    return 0;
}
