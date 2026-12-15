/* Runs the events screen in the runtime and checks what it reports against events.h.
 *
 * export_test runs the same screen as exported C code. Both compare with the same text, so a
 * difference between the exporter and the runtime fails one of them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgui/mg_rt_ts.h>

#include "events.h"

#ifndef EVENTS_XML
#error "EVENTS_XML is the path of events.xml."
#endif

static char g_seen[128];
static char g_log[256];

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

static void on_log(const char *text) { strncat(g_log, text, sizeof g_log - strlen(g_log) - 2); }

static bool store_get(const char *key, int32_t *value) { return ev_store_get(key, value); }
static bool store_set(const char *key, int32_t value) { return ev_store_set(key, value); }
static const mg_rt_ts_store_t k_store = { store_get, store_set };

static const mg_rt_native_t k_seen = { "seen", seen };
static const mg_rt_native_t *const k_natives[] = { &k_seen };
extern const uint8_t studio_font[];
static const mg_font_t k_font = MG_FONT_MEM(studio_font);
static const mg_rt_tag_t *const k_tags[] = { &mg_rt_tag_mgui, &mg_rt_tag_panel, &mg_rt_tag_label, &mg_rt_tag_button, &mg_rt_tag_dialog };

int main(void)
{
    static char memory[8 * 1024];
    static char xml[4096];
    mg_display_t d;
    mg_rt_error_t err;
    FILE *f = fopen(EVENTS_XML, "rb");
    size_t n;
    mg_obj_t *b, *c, *dd;
    mg_rt_doc_t *doc;

    if (!f) { fprintf(stderr, "can't open %s\n", EVENTS_XML); return 1; }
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
    doc = mg_rt_load(mg_screen(), xml, n, &err);
    if (!doc) { fprintf(stderr, "load failed: %s (%s)\n", mg_rt_error_text(&err), g_log); return 1; }

    b = mg_rt_find(doc, "b");
    c = mg_rt_find(doc, "c");
    dd = mg_rt_find(doc, "d");
    if (!b || !c || !dd) { fprintf(stderr, "an element is missing\n"); return 1; }
    mg_emit(b, MG_EV_CLICKED);
    mg_emit(b, MG_EV_CHANGED);
    mg_emit(b, MG_EV_SUBMIT);
    mg_emit(c, MG_EV_CLICKED);
    mg_emit(c, MG_EV_SUBMIT);
    mg_emit(dd, MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "e"), MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "f"), MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "g"), MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "nb"), MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "h"), MG_EV_CLICKED);
    mg_emit(mg_rt_find(doc, "nb"), MG_EV_CLICKED);
    mg_tick(10);
    mg_tick(10);
    if (!mg_rt_ts_exec("late(0, 0)")) { fprintf(stderr, "late failed: %s\n", mg_rt_ts_last_error()); return 1; }
    if (!mg_rt_find(doc, "ask")) { fprintf(stderr, "the events dialog isn't open\n"); return 1; }
    mg_input_key(MG_KEY_ESC);
    mg_tick(10);
    mg_refresh();
    if (!mg_rt_ts_exec("probe(0, 0)")) { fprintf(stderr, "probe failed: %s\n", mg_rt_ts_last_error()); return 1; }
    if (strcmp(g_seen, EVENTS_EXPECTED)) {
        fprintf(stderr, "the runtime reported [%s] and the test expects [%s]; log [%s]\n", g_seen, EVENTS_EXPECTED, g_log);
        return 1;
    }
    {
        int32_t stored = 0;
        if (!ev_store_get("vol", &stored) || stored != EVENTS_STORED || ev_writes != EVENTS_WRITES) {
            fprintf(stderr, "the store holds %d after %d writes, and the test expects %d after %d\n", (int)stored, ev_writes, EVENTS_STORED, EVENTS_WRITES);
            return 1;
        }
    }
    return 0;
}
