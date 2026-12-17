/* Runs the navigation test in the runtime, with two pages, and checks what it reports against nav.h.
 *
 * export_test runs the same screens as exported C code, with the same steps (nav_run.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mui/mui_rt_ts.h>

#include "compile.h"
#include "nav.h"

#ifndef NAV_DIR
#error "NAV_DIR is the folder of nav_a.screen and nav_b.screen."
#endif

static char g_seen[256];
static char g_log[512];
static char g_a[2048], g_b[2048];

static void flush(void *c, const mui_rect_t *a, const uint8_t *p, uint32_t len)
{
    (void)c; (void)a; (void)p; (void)len;
    mui_display_flush_done();
}

static int32_t seen(const char *arg)
{
    strncat(g_seen, arg, sizeof g_seen - strlen(g_seen) - 2);
    strcat(g_seen, ",");
    return 0;
}

static void on_log(const char *text)
{
    strncat(g_log, text, sizeof g_log - strlen(g_log) - 2);
    strcat(g_log, ";");
}

static size_t load(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) return 0;
    n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = 0;
    return n;
}

static size_t g_a_len, g_b_len;
static uint8_t *g_a_screen, *g_b_screen;
static uint32_t g_a_size, g_b_size;
static const void *page_source(const char *name, size_t *len, void *user)
{
    (void)user;
    if (!strcmp(name, "nav_a")) { *len = g_a_size; return g_a_screen; }
    if (!strcmp(name, "nav_b")) { *len = g_b_size; return g_b_screen; }
    return NULL;
}

static const mui_rt_native_t k_seen = { "seen", seen };
static const mui_rt_native_t *const k_natives[] = { &k_seen };
extern const uint8_t studio_font[];
static const mui_font_t k_font = MUI_FONT_MEM(studio_font);
static const mui_rt_tag_t *const k_tags[] = { &mui_rt_tag_mui, &mui_rt_tag_panel, &mui_rt_tag_label, &mui_rt_tag_slider };

static void nv_tick(void)
{
    mui_tick(200);
    mui_rt_tick(200);
}

static void nv_call(const char *fn)
{
    char text[48];
    snprintf(text, sizeof text, "%s(0, 0)", fn);
    (void)mui_rt_ts_exec(text);
}

static mui_obj_t *nv_find(const char *id) { return mui_rt_find(mui_rt_page(), id); }

#include "nav_run.h"

int main(void)
{
    static char memory[8 * 1024];
    mui_display_t d;

    g_a_len = load(NAV_DIR "/nav_a.screen", g_a, sizeof g_a);
    g_b_len = load(NAV_DIR "/nav_b.screen", g_b, sizeof g_b);
    if (!g_a_len || !g_b_len) { fprintf(stderr, "can't read the pages in %s\n", NAV_DIR); return 1; }
    g_a_screen = compile_screen(g_a, g_a_len, &g_a_size);
    g_b_screen = compile_screen(g_b, g_b_len, &g_b_size);
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = flush;
    if (!mui_init(&d)) { fprintf(stderr, "mui_init failed\n"); return 1; }
    mui_style()->font = &k_font;
    mui_rt_register(k_tags, sizeof k_tags / sizeof k_tags[0]);
    mui_rt_set_natives(k_natives, 1);
    mui_rt_set_log(on_log);
    if (!mui_rt_ts_init(memory, sizeof memory)) { fprintf(stderr, "mui_rt_ts_init failed\n"); return 1; }
    mui_rt_set_pages(page_source, NULL);
    if (!mui_rt_navigate("nav_a")) { fprintf(stderr, "can't show nav_a\n"); return 1; }
    mui_rt_tick(0);
    nv_run();
    if (strcmp(g_seen, NAV_EXPECTED) || strstr(g_log, "dropped")) {
        fprintf(stderr, "the runtime reported\n[%s]\nand the test expects\n[%s]\nlog [%s]\n", g_seen, NAV_EXPECTED, g_log);
        return 1;
    }
    return 0;
}
