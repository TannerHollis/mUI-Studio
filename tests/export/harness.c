/* Draws the exported C project once, and writes the framebuffer to a file.
 *
 * The test compares the file with what Studio's canvas draws for the same
 * screen, so it proves that the exported code and the runtime agree. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "ui.h"
#include "ui_hooks.h"
#include "muis.h"
#include "ui_port.h"
#include "events.h"
#include "binds.h"
#include "nav.h"

/* The screens main-menu and "my screen" are in the project as documents too, so assets.h has a macro for each. The names
 * have a hyphen and a space, and the macros only compile if the exporter made them safe. */
static const mui_asset_t g_documents[] = { MUI_DOC_MAIN_MENU, MUI_DOC_MY_SCREEN };
static const uint32_t g_document_sizes[] = { MUI_DOC_MAIN_MENU_SIZE, MUI_DOC_MY_SCREEN_SIZE, MUI_DOC_MAIN_MENU_ORIGINAL_SIZE };

#ifndef BIN_PATH
#error "BIN_PATH is the .bin file of the external memory."
#endif

static uint32_t g_frame[(MUI_STRIDE(MUI_PROJECT_WIDTH) * MUI_PROJECT_HEIGHT + 3) / 4];

/* Writes the frame as 32-bit ARGB, whatever the format of the display, so that the test reads
 * every variant the same way. The expansion of the 5 and 6-bit channels is the one that
 * Studio's canvas uses. */
static void write_frame(FILE *f)
{
    static uint32_t out[MUI_PROJECT_WIDTH * MUI_PROJECT_HEIGHT];
    const uint8_t *fb = (const uint8_t *)g_frame;
    for (int y = 0; y < MUI_PROJECT_HEIGHT; y++) {
        for (int x = 0; x < MUI_PROJECT_WIDTH; x++) {
            uint32_t c = 0;
#if MUI_CFG_FORMAT == MUI_FMT_ARGB8888
            c = ((const uint32_t *)g_frame)[y * MUI_PROJECT_WIDTH + x];
#elif MUI_CFG_FORMAT == MUI_FMT_RGB565
            const uint16_t v = ((const uint16_t *)g_frame)[y * MUI_PROJECT_WIDTH + x];
            const uint32_t r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            c = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#elif MUI_CFG_FORMAT == MUI_FMT_MONO1
            const int on = (fb[y * MUI_STRIDE(MUI_PROJECT_WIDTH) + x / 8] >> (7 - x % 8)) & 1;
            c = on ? 0xFFFFFFu : 0u;
#else
#error "The harness doesn't know this format."
#endif
            out[y * MUI_PROJECT_WIDTH + x] = c;
        }
    }
    (void)fb;
    fwrite(out, sizeof out, 1, f);
}
static FILE *g_bin;
static char g_log[256];
static int g_choice;

static void on_log(const char *text)
{
    strncat(g_log, text, sizeof g_log - strlen(g_log) - 1);
}

void ui_on_on_ok(mui_obj_t *obj, mui_event_t event) { (void)obj; (void)event; }
int32_t ui_native_backlight(const char *argument) { return atoi(argument); }
int32_t ui_native_picked(const char *argument) { g_choice = atoi(argument); return 0; }

bool ui_store_get(const char *key, int32_t *value) { return ev_store_get(key, value); }
bool ui_store_set(const char *key, int32_t value) { return ev_store_set(key, value); }

static char g_seen[1024];
int32_t ui_native_seen(const char *argument)
{
    strncat(g_seen, argument, sizeof g_seen - strlen(g_seen) - 2);
    strcat(g_seen, ",");
    return 0;
}

void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
}

void ui_port_idle(void *ctx) { (void)ctx; }

/* Reads the memory image that Studio wrote, as the board's flash chip would. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    memset(dst, 0, len);
    if (g_bin && addr >= MUI_MEM_QSPI_BASE) {
        fseek(g_bin, (long)(addr - MUI_MEM_QSPI_BASE), SEEK_SET);
        if (fread(dst, 1, len, g_bin) == 0) memset(dst, 0, len);
    }
    mui_storage_read_done();
}

/* An allocator that fails the Nth request, and counts what is alive, so that a test can see that a
 * failed add() left nothing behind. */
static int g_fail_at, g_requests, g_live;
static void *count_alloc(size_t n, void *ctx)
{
    void *p;
    (void)ctx;
    if (g_fail_at && ++g_requests == g_fail_at) return NULL;
    p = malloc(n);
    if (p) g_live++;
    return p;
}
static void count_free(void *p, void *ctx)
{
    (void)ctx;
    if (p) g_live--;
    free(p);
}

static int children_of(const mui_obj_t *o)
{
    int n = 0;
    for (const mui_obj_t *c = o->child; c; c = c->next) n++;
    return n;
}

/* Fails each allocation of an add() in turn. A failed add reports 0, and the box has the same children, the same
 * ids, and the same live allocations as before. One that works adds a panel, which the test deletes again. */
static int events_allocation_test(void)
{
    int failed = 0, worked = 0;
    for (int at = 1; at < 40; at++) {
        const int children = children_of(ui_events_box);
        int live;
        mui_set_allocator(count_alloc, count_free, NULL);
        live = g_live;
        g_fail_at = 0;
        g_requests = 0;
        ui_events_p1 = ui_events_p2 = ui_events_p3 = NULL;
        g_fail_at = at;
        g_seen[0] = 0;
        muis_dispatch("try_add", 0, 0);
        g_fail_at = 0;
        if (!strcmp(g_seen, "0,")) {
            failed++;
            if (children_of(ui_events_box) != children || g_live != live || ui_events_p1 || ui_events_p2 || ui_events_p3) {
                fprintf(stderr, "a failed add (request %d) left something behind: %d children (was %d), %d live (was %d)\n", at, children_of(ui_events_box), children, g_live, live);
                return 0;
            }
        } else if (!strcmp(g_seen, "1,")) {
            worked++;
            if (children_of(ui_events_box) != children + 1 || !ui_events_p1 || !ui_events_p2 || !ui_events_p3) { fprintf(stderr, "an add that worked has no panel or ids\n"); return 0; }
            mui_obj_delete(ui_events_p1);
        } else {
            fprintf(stderr, "try_add reported [%s]\n", g_seen);
            return 0;
        }
        if (worked) break;
    }
    if (!failed || !worked) { fprintf(stderr, "the allocation test saw %d failures and %d successes\n", failed, worked); return 0; }
    return 1;
}

static void bd_tick(void) { ui_tick(200); }
static void bd_call(const char *fn) { muis_dispatch(fn, 0, 0); }
static mui_obj_t *bd_slider(void) { return ui_binds_sl; }

#include "binds_run.h"

static void nv_tick(void) { ui_tick(200); }
static void nv_call(const char *fn) { muis_dispatch(fn, 0, 0); }
static mui_obj_t *nv_find(const char *id)
{
    if (!strcmp(id, "sl")) return ui_nav_a_sl;
    if (!strcmp(id, "s2")) return ui_nav_b_s2;
    return NULL;
}

#include "nav_run.h"

int main(int argc, char **argv)
{
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = MUI_PROJECT_WIDTH;
    d.height = MUI_PROJECT_HEIGHT;
    d.framebuffer = (uint8_t *)g_frame;
    if (argc < 2) return 2;
    g_bin = fopen(BIN_PATH, "rb");
    if (!g_bin) { fprintf(stderr, "can't open %s\n", BIN_PATH); return 1; }
    if (!ui_init(&d)) { fprintf(stderr, "ui_init failed\n"); return 1; }
    mui_refresh();
    FILE *f = fopen(argv[1], "wb");
    if (!f) return 1;
    write_frame(f);
    fclose(f);

    /* The third screen has a tab view, a keyboard, and an open dialog. */
    if (argc > 2) {
        if (!ui_show("widgets")) { fprintf(stderr, "ui_show widgets failed\n"); return 1; }
        mui_refresh();
        f = fopen(argv[2], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);

        /* Answer the dialog, once with Esc and once by tapping a button. Its handler runs while
         * the dialog exists and sees the button's number. Then the dialog and every pointer to
         * it are gone, and a script that names it later gets an error and not a deleted object. */
        muis_set_log(on_log);
        for (int tapped = 0; tapped < 2; ++tapped) {
            if (tapped && !ui_show("widgets")) return 1;
            mui_refresh();
            g_choice = -9;
            g_log[0] = 0;
            if (!ui_widgets_ask || !mui_obj_valid(ui_widgets_ask)) { fprintf(stderr, "the dialog isn't open\n"); return 1; }
            if (tapped) {
                const mui_rect_t r = mui_obj_screen_rect(ui_widgets_ask);
                mui_input_pointer((int16_t)(r.x + r.w - 12), (int16_t)(r.y + r.h - 12), true);     /* the last button, "Save" */
                mui_input_pointer((int16_t)(r.x + r.w - 12), (int16_t)(r.y + r.h - 12), false);
            } else {
                mui_input_key(MUI_KEY_ESC);
                ui_tick(1);
                ui_tick(1);
            }
            mui_refresh();
            if (g_choice != (tapped ? 1 : -1)) { fprintf(stderr, "the handler saw the choice %d\n", g_choice); return 1; }
            if (ui_widgets_ask) { fprintf(stderr, "the pointer to the closed dialog is still set\n"); return 1; }
            ui_tick(20);                               /* the script's timer reads the dialog */
            if (!strstr(g_log, "no such element")) { fprintf(stderr, "a script read a closed dialog without an error: [%s]\n", g_log); return 1; }
        }
    }

    /* The second screen has an image, and scripts. Dump its first frame, and then it must
     * survive a tick. */
    if (!ui_show("settings")) { fprintf(stderr, "ui_show failed\n"); return 1; }
    mui_refresh();
    if (argc > 3) {
        f = fopen(argv[3], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);
    }
    ui_tick(600);
    mui_refresh();
    ui_tick(600);
    mui_refresh();
    /* The layout screen: a column, rows, and a grid. */
    if (!ui_show("layout")) { fprintf(stderr, "ui_show layout failed\n"); return 1; }
    mui_refresh();
    if (argc > 4) {
        f = fopen(argv[4], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);
    }
    /* Screens whose file names have a hyphen and a space: the symbols are made safe, and ui_show() takes the real name. */
    if (!ui_show("main-menu") || !ui_show("my screen")) { fprintf(stderr, "ui_show of an odd name failed\n"); return 1; }
    mui_refresh();
    if (g_documents[0].addr == 0u || g_documents[1].addr == 0u || g_document_sizes[0] == 0u || g_document_sizes[1] == 0u) return 1;
    /* The events screen attaches handlers with `on`. The same screen runs in the runtime in twin.c, and both
     * must report what events.h says: a second `on` replaces the first, the other events keep the handler
     * that an attribute names, and the target can be a variable or sit inside a function. */
    g_seen[0] = 0;
    ev_used = ev_writes = 0;
    if (!ui_show("events")) { fprintf(stderr, "ui_show events failed\n"); return 1; }
    mui_emit(ui_events_b, MUI_EV_CLICKED);
    mui_emit(ui_events_b, MUI_EV_CHANGED);
    mui_emit(ui_events_b, MUI_EV_SUBMIT);
    mui_emit(ui_events_c, MUI_EV_CLICKED);
    mui_emit(ui_events_c, MUI_EV_SUBMIT);
    mui_emit(ui_events_d, MUI_EV_CLICKED);
    mui_emit(ui_events_e, MUI_EV_CLICKED);
    mui_emit(ui_events_f, MUI_EV_CLICKED);
    mui_emit(ui_events_g, MUI_EV_CLICKED);
    mui_emit(ui_events_nb, MUI_EV_CLICKED);
    mui_emit(ui_events_h, MUI_EV_CLICKED);
    mui_emit(ui_events_nb, MUI_EV_CLICKED);
    ui_tick(1);
    ui_tick(1);
    muis_dispatch("late", 0, 0);
    if (!ui_events_ask || !mui_obj_valid(ui_events_ask)) { fprintf(stderr, "the events dialog isn't open\n"); return 1; }
    mui_input_key(MUI_KEY_ESC);
    ui_tick(1);
    ui_tick(1);
    mui_refresh();
    if (ui_events_ask) { fprintf(stderr, "the pointer to the closed events dialog is still set\n"); return 1; }
    muis_dispatch("probe", 0, 0);
    if (strcmp(g_seen, EVENTS_EXPECTED)) { fprintf(stderr, "the events screen reported [%s] and the test expects [%s]\n", g_seen, EVENTS_EXPECTED); return 1; }
    {
        int32_t stored = 0;
        if (!ev_store_get("vol", &stored) || stored != EVENTS_STORED || ev_writes != EVENTS_WRITES) {
            fprintf(stderr, "the store holds %d after %d writes, and the test expects %d after %d\n", (int)stored, ev_writes, EVENTS_STORED, EVENTS_WRITES);
            return 1;
        }
    }

    if (!events_allocation_test()) return 1;

    /* The binds screen runs the same steps as the runtime does in twin_binds.c. */
    g_seen[0] = 0;
    ev_used = ev_writes = 0;
    if (!ui_show("binds")) { fprintf(stderr, "ui_show binds failed\n"); return 1; }
    bd_run();
    if (strcmp(g_seen, BINDS_EXPECTED)) { fprintf(stderr, "the binds screen reported\n[%s]\nand the test expects\n[%s]\n", g_seen, BINDS_EXPECTED); return 1; }

    /* A change of screen with live bindings, as the runtime does it in twin_nav.c. */
    g_seen[0] = 0;
    g_log[0] = 0;
    muis_set_log(on_log);
    if (!ui_show("nav_a")) { fprintf(stderr, "ui_show nav_a failed\n"); return 1; }
    nv_run();
    if (strcmp(g_seen, NAV_EXPECTED) || strstr(g_log, "dropped")) { fprintf(stderr, "the navigation test reported\n[%s]\nand the test expects\n[%s]\nlog [%s]\n", g_seen, NAV_EXPECTED, g_log); return 1; }

    if (!ui_show("main")) return 1;
    return 0;
}
