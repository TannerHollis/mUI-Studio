// SPDX-License-Identifier: GPL-3.0-only
/* The same clicks as exported.c, on the screen bundle in the runtime. */
#include <stdio.h>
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
    mui_rt_tick(20);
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
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = flush;
    CHECK(mui_rt_mem_setup(&d));            /* every feature is allocated: the build has MUI_RT_MEM_PROFILE=MUI_RT_MEM_DYNAMIC */
    CHECK(mui_init(&d));
    static const mui_rt_tag_t *const tags[] = { &mui_rt_tag_mui, &mui_rt_tag_panel, &mui_rt_tag_label, &mui_rt_tag_button };
    mui_rt_register(tags, 4);
    static uint32_t memory[1024];
    mui_rt_sc_config_t config;
    memset(&config, 0, sizeof config);
    config.memory = memory;
    config.memory_size = sizeof memory;
    mui_rt_set_log(say);
    CHECK(mui_rt_set_bundle(&mui_ui));
    CHECK(mui_rt_sc_start(&mui_ui, &config) == MUI_SC_OK);
    CHECK(mui_rt_navigate(MUI_SCREEN_MAIN));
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
