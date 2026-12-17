/* Runs the binds screen in the runtime and checks what it reports against binds.h.
 *
 * export_test runs the same screen as exported C code, with the same steps (binds_run.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mui/mui_rt_ts.h>

#include "compile.h"
#include "events.h"
#include "binds.h"

#ifndef BINDS_SCREEN
#error "BINDS_SCREEN is the path of binds.screen."
#endif

static char g_seen[1024];
static char g_log[512];
static mui_rt_doc_t *g_doc;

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

static bool store_get(const char *key, int32_t *value) { return ev_store_get(key, value); }
static bool store_set(const char *key, int32_t value) { return ev_store_set(key, value); }
static const mui_rt_ts_store_t k_store = { store_get, store_set };

static const mui_rt_native_t k_seen = { "seen", seen };
static const mui_rt_native_t *const k_natives[] = { &k_seen };
extern const uint8_t studio_font[];
static const mui_font_t k_font = MUI_FONT_MEM(studio_font);
static const mui_rt_tag_t *const k_tags[] = { &mui_rt_tag_mui, &mui_rt_tag_panel, &mui_rt_tag_label, &mui_rt_tag_slider };

static void bd_tick(void)
{
    mui_tick(200);
    mui_rt_tick(200);
}

static void bd_call(const char *fn)
{
    char text[48];
    snprintf(text, sizeof text, "%s(0, 0)", fn);
    (void)mui_rt_ts_exec(text);                 /* h_many stops with an error, and the test expects that */
}

static mui_obj_t *bd_slider(void) { return mui_rt_find(g_doc, "sl"); }

#include "binds_run.h"

/* The templates of fixture.muiproj.in */
static const struct { const char *name, *text; } k_text[] = {
    { "Old", "<mui><label text='old'/></mui>" },
    { "New", "<mui><label text='new'/></mui>" },
};
static mui_rt_template_t g_templates[sizeof k_text / sizeof k_text[0]];

static void set_templates(void)
{
    for (size_t i = 0; i < sizeof k_text / sizeof k_text[0]; i++) {
        g_templates[i].name = k_text[i].name;
        g_templates[i].data = compile_screen(k_text[i].text, strlen(k_text[i].text), &g_templates[i].size);
    }
    mui_rt_set_templates(g_templates, sizeof k_text / sizeof k_text[0]);
}

int main(void)
{
    static char memory[8 * 1024];
    static char xml[4096];
    mui_display_t d;
    mui_rt_error_t err;
    FILE *f = fopen(BINDS_SCREEN, "rb");
    size_t n;

    if (!f) { fprintf(stderr, "can't open %s\n", BINDS_SCREEN); return 1; }
    n = fread(xml, 1, sizeof xml - 1, f);
    fclose(f);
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
    mui_rt_ts_set_store(&k_store);
    set_templates();
    g_doc = load_screen(xml, n, &err);
    if (!g_doc) { fprintf(stderr, "load failed: %s (%s)\n", mui_rt_error_text(&err), g_log); return 1; }
    bd_run();
    if (strcmp(g_seen, BINDS_EXPECTED)) {
        fprintf(stderr, "the runtime reported\n[%s]\nand the test expects\n[%s]\nlog [%s]\n", g_seen, BINDS_EXPECTED, g_log);
        return 1;
    }
    return 0;
}
