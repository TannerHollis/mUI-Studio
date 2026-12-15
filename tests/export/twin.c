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

static const mg_rt_native_t k_seen = { "seen", seen };
static const mg_rt_native_t *const k_natives[] = { &k_seen };
static const mg_rt_tag_t *const k_tags[] = { &mg_rt_tag_mgui, &mg_rt_tag_button };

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
    mg_rt_register(k_tags, sizeof k_tags / sizeof k_tags[0]);
    mg_rt_set_natives(k_natives, 1);
    mg_rt_set_log(on_log);
    if (!mg_rt_ts_init(memory, sizeof memory)) { fprintf(stderr, "mg_rt_ts_init failed\n"); return 1; }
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
    if (strcmp(g_seen, EVENTS_EXPECTED)) {
        fprintf(stderr, "the runtime reported [%s] and the test expects [%s]; log [%s]\n", g_seen, EVENTS_EXPECTED, g_log);
        return 1;
    }
    return 0;
}
