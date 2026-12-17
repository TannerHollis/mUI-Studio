/* A firmware for the bundle that Studio builds from the fixture in this folder: it compiles the C arrays and the
 * generated board_api.c, starts the script engine with mg_rt_sc_start(), and clicks through the screens. */
#include <stdio.h>
#include <string.h>

#include "mgui/mg_rt_sc.h"
#include "board_api.h"
#include "mgui_bundle.h"

static int g_reports[16], g_count;
static int32_t g_stored = 40, g_saves;          /* the persist variable, as the storage holds it */

void board_report(int32_t value) { if (g_count < 16) g_reports[g_count++] = value; }

static bool load(uint32_t key, void *data, uint32_t size, void *user)
{
    (void)key;
    (void)user;
    if (size != sizeof g_stored) return false;
    memcpy(data, &g_stored, size);
    return true;
}

static void save(uint32_t key, const void *data, uint32_t size, void *user)
{
    (void)key;
    (void)user;
    if (size == sizeof g_stored) memcpy(&g_stored, data, size);
    g_saves++;
}

static void flush(void *ctx, const mg_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx;
    (void)area;
    (void)pixels;
    (void)len;
    mg_display_flush_done();
}

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* One turn of the main loop. A page change that was asked for happens here. */
static void turn(void)
{
    mg_tick(20);
    mg_rt_tick(20);
    mg_refresh();
}

static mg_obj_t *element(const char *id) { return mg_rt_find(mg_rt_page(), id); }

static void click(const mg_obj_t *o)
{
    const mg_rect_t r = mg_obj_screen_rect(o);
    mg_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), true);
    mg_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), false);
    turn();
}

int main(void)
{
    mg_display_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = flush;
    CHECK(mg_init(&d));
    static const mg_rt_tag_t *const tags[] = { &mg_rt_tag_mgui, &mg_rt_tag_label, &mg_rt_tag_button, &mg_rt_tag_slider,
                                                &mg_rt_tag_progress };
    mg_rt_register(tags, 5);

    static uint32_t memory[512];
    mg_rt_sc_config_t config;
    memset(&config, 0, sizeof config);
    config.memory = memory;
    config.memory_size = sizeof memory;
    config.boards = board_api_table;
    config.board_count = BOARD_API_COUNT;
    config.load = load;
    config.save = save;
    CHECK(mg_rt_set_bundle(&mgui_ui));
    CHECK(mg_rt_sc_start(&mgui_ui, &config) == MG_SC_OK);
    CHECK(mg_rt_navigate(MGUI_SCREEN_MAIN));
    turn();

    click(element("go"));
    CHECK(g_count == 1 && g_reports[0] == 1 + 100 + 10 + 6);
    CHECK(!strcmp(mg_label_text(element("status")), "pressed"));
    CHECK(mg_slider_value(element("level")) == 6);

    CHECK(board_raise_alarm_raised(mg_rt_sc_vm(), 42));
    CHECK(g_count == 2 && g_reports[1] == 42);
    CHECK(!strcmp(mg_label_text(element("status")), "alarm"));

    /* The persist variable was loaded as 40, so the handler reports 41 and saves it. */
    CHECK(mg_rt_navigate(MGUI_SCREEN_PLAIN));
    turn();
    click(element("only"));
    CHECK(g_count == 3 && g_reports[2] == 41);
    CHECK(g_saves >= 1 && g_stored == 41);

    CHECK(mg_rt_navigate(MGUI_SCREEN_MAIN));
    turn();
    click(element("next"));
    CHECK(element("mark") != NULL);
    click(element("mark"));
    click(element("mark"));
    CHECK(g_count == 5 && g_reports[3] == 1002 && g_reports[4] == 1003);
    CHECK(!strcmp(mg_label_text(element("status")), "two"));

    /* The same as in the C export: bind, find(), remove(), animate(), a timer, and back(). */
    CHECK(!strcmp(mg_label_text(element("copy")), "often"));
    click(element("more"));
    CHECK(element("gone") == NULL);
    CHECK(g_count == 5);                            /* the timer isn't due yet */
    for (int i = 0; i < 20; i++) turn();
    CHECK(g_count == 6 && g_reports[5] == 7);
    CHECK(element("go") != NULL && element("more") == NULL);
    printf("ok\n");
    return 0;
}
