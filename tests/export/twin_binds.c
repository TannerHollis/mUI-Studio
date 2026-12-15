/* Runs the binds screen in the runtime and checks what it reports against binds.h.
 *
 * export_test runs the same screen as exported C code, with the same steps (binds_run.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgui/mg_rt_ts.h>

#include "events.h"
#include "binds.h"

#ifndef BINDS_XML
#error "BINDS_XML is the path of binds.xml."
#endif

static char g_seen[1024];
static char g_log[512];
static mg_rt_doc_t *g_doc;

static void flush(void *c, const mg_rect_t *a, const uint8_t *p, uint32_t len)
{
    (void)c; (void)a; (void)p; (void)len;
    mg_display_flush_done();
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
static const mg_rt_ts_store_t k_store = { store_get, store_set };

static const mg_rt_native_t k_seen = { "seen", seen };
static const mg_rt_native_t *const k_natives[] = { &k_seen };
extern const uint8_t studio_font[];
static const mg_font_t k_font = MG_FONT_MEM(studio_font);
static const mg_rt_tag_t *const k_tags[] = { &mg_rt_tag_mgui, &mg_rt_tag_panel, &mg_rt_tag_label, &mg_rt_tag_slider };

static void bd_tick(void)
{
    mg_tick(200);
    mg_rt_tick(200);
}

static void bd_call(const char *fn)
{
    char text[48];
    snprintf(text, sizeof text, "%s(0, 0)", fn);
    (void)mg_rt_ts_exec(text);                  /* h_many stops with an error, and the test expects that */
}

static mg_obj_t *bd_slider(void) { return mg_rt_find(g_doc, "sl"); }

#include "binds_run.h"

int main(void)
{
    static char memory[8 * 1024];
    static char xml[4096];
    mg_display_t d;
    mg_rt_error_t err;
    FILE *f = fopen(BINDS_XML, "rb");
    size_t n;

    if (!f) { fprintf(stderr, "can't open %s\n", BINDS_XML); return 1; }
    n = fread(xml, 1, sizeof xml - 1, f);
    fclose(f);
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = flush;
    if (!mg_init(&d)) { fprintf(stderr, "mg_init failed\n"); return 1; }
    mg_style()->font = &k_font;
    mg_rt_register(k_tags, sizeof k_tags / sizeof k_tags[0]);
    mg_rt_set_natives(k_natives, 1);
    mg_rt_set_log(on_log);
    if (!mg_rt_ts_init(memory, sizeof memory)) { fprintf(stderr, "mg_rt_ts_init failed\n"); return 1; }
    mg_rt_ts_set_store(&k_store);
    g_doc = mg_rt_load(mg_screen(), xml, n, &err);
    if (!g_doc) { fprintf(stderr, "load failed: %s (%s)\n", mg_rt_error_text(&err), g_log); return 1; }
    bd_run();
    if (strcmp(g_seen, BINDS_EXPECTED)) {
        fprintf(stderr, "the runtime reported\n[%s]\nand the test expects\n[%s]\nlog [%s]\n", g_seen, BINDS_EXPECTED, g_log);
        return 1;
    }
    return 0;
}
