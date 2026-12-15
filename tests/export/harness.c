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
#include "mgs.h"
#include "ui_port.h"
#include "events.h"

/* The screens main-menu and "my screen" are in the project as documents too, so assets.h has a macro for each. The names
 * have a hyphen and a space, and the macros only compile if the exporter made them safe. */
static const mg_asset_t g_documents[] = { MG_DOC_MAIN_MENU, MG_DOC_MY_SCREEN };
static const uint32_t g_document_sizes[] = { MG_DOC_MAIN_MENU_SIZE, MG_DOC_MY_SCREEN_SIZE, MG_DOC_MAIN_MENU_ORIGINAL_SIZE };

#ifndef BIN_PATH
#error "BIN_PATH is the .bin file of the external memory."
#endif

static uint32_t g_frame[(MG_STRIDE(MG_PROJECT_WIDTH) * MG_PROJECT_HEIGHT + 3) / 4];

/* Writes the frame as 32-bit ARGB, whatever the format of the display, so that the test reads
 * every variant the same way. The expansion of the 5 and 6-bit channels is the one that
 * Studio's canvas uses. */
static void write_frame(FILE *f)
{
    static uint32_t out[MG_PROJECT_WIDTH * MG_PROJECT_HEIGHT];
    const uint8_t *fb = (const uint8_t *)g_frame;
    for (int y = 0; y < MG_PROJECT_HEIGHT; y++) {
        for (int x = 0; x < MG_PROJECT_WIDTH; x++) {
            uint32_t c = 0;
#if MG_CFG_FORMAT == MG_FMT_ARGB8888
            c = ((const uint32_t *)g_frame)[y * MG_PROJECT_WIDTH + x];
#elif MG_CFG_FORMAT == MG_FMT_RGB565
            const uint16_t v = ((const uint16_t *)g_frame)[y * MG_PROJECT_WIDTH + x];
            const uint32_t r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            c = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#elif MG_CFG_FORMAT == MG_FMT_MONO1
            const int on = (fb[y * MG_STRIDE(MG_PROJECT_WIDTH) + x / 8] >> (7 - x % 8)) & 1;
            c = on ? 0xFFFFFFu : 0u;
#else
#error "The harness doesn't know this format."
#endif
            out[y * MG_PROJECT_WIDTH + x] = c;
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

void ui_on_on_ok(mg_obj_t *obj, mg_event_t event) { (void)obj; (void)event; }
int32_t ui_native_backlight(const char *argument) { return atoi(argument); }
int32_t ui_native_picked(const char *argument) { g_choice = atoi(argument); return 0; }

bool ui_store_get(const char *key, int32_t *value) { return ev_store_get(key, value); }
bool ui_store_set(const char *key, int32_t value) { return ev_store_set(key, value); }

static char g_seen[128];
int32_t ui_native_seen(const char *argument)
{
    strncat(g_seen, argument, sizeof g_seen - strlen(g_seen) - 2);
    strcat(g_seen, ",");
    return 0;
}

void ui_port_flush(void *ctx, const mg_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
}

void ui_port_idle(void *ctx) { (void)ctx; }

/* Reads the memory image that Studio wrote, as the board's flash chip would. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    memset(dst, 0, len);
    if (g_bin && addr >= MG_MEM_QSPI_BASE) {
        fseek(g_bin, (long)(addr - MG_MEM_QSPI_BASE), SEEK_SET);
        if (fread(dst, 1, len, g_bin) == 0) memset(dst, 0, len);
    }
    mg_storage_read_done();
}

int main(int argc, char **argv)
{
    mg_display_t d;
    memset(&d, 0, sizeof d);
    d.width = MG_PROJECT_WIDTH;
    d.height = MG_PROJECT_HEIGHT;
    d.framebuffer = (uint8_t *)g_frame;
    if (argc < 2) return 2;
    g_bin = fopen(BIN_PATH, "rb");
    if (!g_bin) { fprintf(stderr, "can't open %s\n", BIN_PATH); return 1; }
    if (!ui_init(&d)) { fprintf(stderr, "ui_init failed\n"); return 1; }
    mg_refresh();
    FILE *f = fopen(argv[1], "wb");
    if (!f) return 1;
    write_frame(f);
    fclose(f);

    /* The third screen has a tab view, a keyboard, and an open dialog. */
    if (argc > 2) {
        if (!ui_show("widgets")) { fprintf(stderr, "ui_show widgets failed\n"); return 1; }
        mg_refresh();
        f = fopen(argv[2], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);

        /* Answer the dialog, once with Esc and once by tapping a button. Its handler runs while
         * the dialog exists and sees the button's number. Then the dialog and every pointer to
         * it are gone, and a script that names it later gets an error and not a deleted object. */
        mgs_set_log(on_log);
        for (int tapped = 0; tapped < 2; ++tapped) {
            if (tapped && !ui_show("widgets")) return 1;
            mg_refresh();
            g_choice = -9;
            g_log[0] = 0;
            if (!ui_widgets_ask || !mg_obj_valid(ui_widgets_ask)) { fprintf(stderr, "the dialog isn't open\n"); return 1; }
            if (tapped) {
                const mg_rect_t r = mg_obj_screen_rect(ui_widgets_ask);
                mg_input_pointer((int16_t)(r.x + r.w - 12), (int16_t)(r.y + r.h - 12), true);      /* the last button, "Save" */
                mg_input_pointer((int16_t)(r.x + r.w - 12), (int16_t)(r.y + r.h - 12), false);
            } else {
                mg_input_key(MG_KEY_ESC);
                ui_tick(1);
                ui_tick(1);
            }
            mg_refresh();
            if (g_choice != (tapped ? 1 : -1)) { fprintf(stderr, "the handler saw the choice %d\n", g_choice); return 1; }
            if (ui_widgets_ask) { fprintf(stderr, "the pointer to the closed dialog is still set\n"); return 1; }
            ui_tick(20);                               /* the script's timer reads the dialog */
            if (!strstr(g_log, "no such element")) { fprintf(stderr, "a script read a closed dialog without an error: [%s]\n", g_log); return 1; }
        }
    }

    /* The second screen has an image, and scripts. Dump its first frame, and then it must
     * survive a tick. */
    if (!ui_show("settings")) { fprintf(stderr, "ui_show failed\n"); return 1; }
    mg_refresh();
    if (argc > 3) {
        f = fopen(argv[3], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);
    }
    ui_tick(600);
    mg_refresh();
    ui_tick(600);
    mg_refresh();
    /* The layout screen: a column, rows, and a grid. */
    if (!ui_show("layout")) { fprintf(stderr, "ui_show layout failed\n"); return 1; }
    mg_refresh();
    if (argc > 4) {
        f = fopen(argv[4], "wb");
        if (!f) return 1;
        write_frame(f);
        fclose(f);
    }
    /* Screens whose file names have a hyphen and a space: the symbols are made safe, and ui_show() takes the real name. */
    if (!ui_show("main-menu") || !ui_show("my screen")) { fprintf(stderr, "ui_show of an odd name failed\n"); return 1; }
    mg_refresh();
    if (g_documents[0].addr == 0u || g_documents[1].addr == 0u || g_document_sizes[0] == 0u || g_document_sizes[1] == 0u) return 1;
    /* The events screen attaches handlers with `on`. The same screen runs in the runtime in twin.c, and both
     * must report what events.h says: a second `on` replaces the first, the other events keep the handler
     * that an attribute names, and the target can be a variable or sit inside a function. */
    g_seen[0] = 0;
    ev_used = ev_writes = 0;
    if (!ui_show("events")) { fprintf(stderr, "ui_show events failed\n"); return 1; }
    mg_emit(ui_events_b, MG_EV_CLICKED);
    mg_emit(ui_events_b, MG_EV_CHANGED);
    mg_emit(ui_events_b, MG_EV_SUBMIT);
    mg_emit(ui_events_c, MG_EV_CLICKED);
    mg_emit(ui_events_c, MG_EV_SUBMIT);
    mg_emit(ui_events_d, MG_EV_CLICKED);
    mg_emit(ui_events_e, MG_EV_CLICKED);
    mg_emit(ui_events_f, MG_EV_CLICKED);
    mg_emit(ui_events_g, MG_EV_CLICKED);
    if (!ui_events_ask || !mg_obj_valid(ui_events_ask)) { fprintf(stderr, "the events dialog isn't open\n"); return 1; }
    mg_input_key(MG_KEY_ESC);
    ui_tick(1);
    ui_tick(1);
    mg_refresh();
    if (ui_events_ask) { fprintf(stderr, "the pointer to the closed events dialog is still set\n"); return 1; }
    mgs_dispatch("probe", 0, 0);
    if (strcmp(g_seen, EVENTS_EXPECTED)) { fprintf(stderr, "the events screen reported [%s] and the test expects [%s]\n", g_seen, EVENTS_EXPECTED); return 1; }
    {
        int32_t stored = 0;
        if (!ev_store_get("vol", &stored) || stored != EVENTS_STORED || ev_writes != EVENTS_WRITES) {
            fprintf(stderr, "the store holds %d after %d writes, and the test expects %d after %d\n", (int)stored, ev_writes, EVENTS_STORED, EVENTS_WRITES);
            return 1;
        }
    }

    if (!ui_show("main")) return 1;
    return 0;
}
