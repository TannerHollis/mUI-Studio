// SPDX-License-Identifier: GPL-3.0-only
/* The same clicks as exported.c, on the screen bundle in the runtime. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mui/mui_rt_sc.h"
#include "ui_bundle_data.h"

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static void flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
    mui_display_flush_done();
}

static void say(const char *text) { printf("log: %s\n", text); }

static void turn(void)
{
    mui_tick(20);
    mui_refresh();
}

static mui_obj_t *element(const char *id) { return mui_rt_find(mui_rt_page(), id); }

static void click(mui_obj_t *o)
{
    mui_emit(o, MUI_EV_CLICKED);
    turn();
}

int main(void)
{
    mui_config_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.flush = flush;
    d.alloc = malloc;
    d.free = free;
    CHECK(mui_begin(&d));
    mui_rt_app_t app;
    memset(&app, 0, sizeof app);
    app.opened = &mui_ui;
    app.start = MUI_SCREEN_MAIN;
    app.log = say;
    CHECK(mui_rt_begin(&app));
    turn();
    mui_obj_t *list = element("list");
    CHECK(list && !list->child);
    click(element("go"));
    mui_obj_t *row = list->child;
    CHECK(row && !row->next);
    CHECK(row->child && mui_is_label(row->child) && !strcmp(mui_label_text(row->child), "hot"));
    mui_obj_t *del = row->child->next;
    CHECK(del && mui_is_button(del));
    click(del);
    CHECK(!list->child);
    printf("ok\n");
    return 0;
}
