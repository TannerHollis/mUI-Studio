/* Runs the events screen in the runtime and checks what it reports against events.h.
 *
 * export_test runs the same screen as exported C code. Both compare with the same text, so a
 * difference between the exporter and the runtime fails one of them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mui/mui_rt_ts.h>

#include "compile.h"
#include "events.h"

#ifndef EVENTS_SCREEN
#error "EVENTS_SCREEN is the path of events.screen."
#endif

static char g_seen[128];
static char g_log[256];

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

static void on_log(const char *text) { strncat(g_log, text, sizeof g_log - strlen(g_log) - 2); }

static bool store_get(const char *key, int32_t *value) { return ev_store_get(key, value); }
static bool store_set(const char *key, int32_t value) { return ev_store_set(key, value); }
static const mui_rt_ts_store_t k_store = { store_get, store_set };

static const mui_rt_native_t k_seen = { "seen", seen };
static const mui_rt_native_t *const k_natives[] = { &k_seen };
extern const uint8_t studio_font[];
static const mui_font_t k_font = MUI_FONT_MEM(studio_font);
static const mui_rt_tag_t *const k_tags[] = { &mui_rt_tag_mui, &mui_rt_tag_panel, &mui_rt_tag_label, &mui_rt_tag_button, &mui_rt_tag_dialog };

/* The templates of fixture.muiproj.in */
static const struct { const char *name, *text; } k_text[] = {
    { "Nb", "<mui><button x='10' y='10' w='60' h='20' onclick='attr_added'/></mui>" },
    { "Tag", "<mui><panel x='80' y='10' w='40' h='16'><label id='title' text='hi'/></panel></mui>" },
    { "Box", "<mui><panel x='0' y='40' w='50' h='20'><button id='p2' x='0' y='0' w='10' h='10'/><label id='p3' text='x'/></panel></mui>" },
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
    FILE *f = fopen(EVENTS_SCREEN, "rb");
    size_t n;
    mui_obj_t *b, *c, *dd;
    mui_rt_doc_t *doc;

    if (!f) { fprintf(stderr, "can't open %s\n", EVENTS_SCREEN); return 1; }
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
    doc = load_screen(xml, n, &err);
    if (!doc) { fprintf(stderr, "load failed: %s (%s)\n", mui_rt_error_text(&err), g_log); return 1; }

    b = mui_rt_find(doc, "b");
    c = mui_rt_find(doc, "c");
    dd = mui_rt_find(doc, "d");
    if (!b || !c || !dd) { fprintf(stderr, "an element is missing\n"); return 1; }
    mui_emit(b, MUI_EV_CLICKED);
    mui_emit(b, MUI_EV_CHANGED);
    mui_emit(b, MUI_EV_SUBMIT);
    mui_emit(c, MUI_EV_CLICKED);
    mui_emit(c, MUI_EV_SUBMIT);
    mui_emit(dd, MUI_EV_CLICKED);
    mui_emit(mui_rt_find(doc, "e"), MUI_EV_CLICKED);
    mui_emit(mui_rt_find(doc, "f"), MUI_EV_CLICKED);
    mui_emit(mui_rt_find(doc, "g"), MUI_EV_CLICKED);
    /* the first copy in the box is the button */
    mui_emit(mui_rt_find(doc, "box")->child, MUI_EV_CLICKED);
    mui_emit(mui_rt_find(doc, "h"), MUI_EV_CLICKED);
    mui_emit(mui_rt_find(doc, "box")->child, MUI_EV_CLICKED);
    mui_tick(10);
    mui_tick(10);
    if (!mui_rt_ts_exec("late(0, 0)")) { fprintf(stderr, "late failed: %s\n", mui_rt_ts_last_error()); return 1; }
    if (!mui_rt_find(doc, "ask")) { fprintf(stderr, "the events dialog isn't open\n"); return 1; }
    mui_input_key(MUI_KEY_ESC);
    mui_tick(10);
    mui_refresh();
    if (!mui_rt_ts_exec("probe(0, 0)")) { fprintf(stderr, "probe failed: %s\n", mui_rt_ts_last_error()); return 1; }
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
