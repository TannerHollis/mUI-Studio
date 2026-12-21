// SPDX-License-Identifier: GPL-3.0-only
/* Runs the C export of a project whose scripts are in the typed language: it clicks the buttons and looks at what
 * the scripts did. The fixture is in this folder. */
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "ui_hooks.h"
#include "ui_port.h"
#include "muis_scripts.h"

static int g_reports[16], g_count, g_hook;
static int32_t g_stored = 40;          /* the persist variable, as the storage holds it */

void board_report(int32_t value) { if (g_count < 16) g_reports[g_count++] = value; }
void muis_print(const char *text) { (void)text; }
bool muis_load(uint32_t key, void *data, uint32_t size)
{
    (void)key;
    if (size != sizeof g_stored) return false;
    memcpy(data, &g_stored, size);
    return true;
}
void muis_save(uint32_t key, const void *data, uint32_t size)
{
    (void)key;
    if (size == sizeof g_stored) memcpy(&g_stored, data, size);
}
void ui_on_in_firmware(mui_obj_t *obj, mui_event_t event) { (void)obj; (void)event; g_hook++; }
void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
    mui_display_flush_done();
}
void ui_port_idle(void *ctx) { (void)ctx; }

#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static void click(const mui_obj_t *o)
{
    const mui_rect_t r = mui_obj_screen_rect(o);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), true);
    mui_input_pointer((int16_t)(r.x + r.w / 2), (int16_t)(r.y + r.h / 2), false);
    ui_tick(20);
}

int main(void)
{
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = 320;
    d.height = 240;
    d.band_lines = 16;
    d.flush = ui_port_flush;
    d.idle = ui_port_idle;
    CHECK(ui_init(&d));
    mui_refresh();

    /* A handler of the screen: it reads and writes elements, and calls the board and the root script. */
    click(ui_main_go);
    CHECK(g_count == 1 && g_reports[0] == 1 + 100 + 10 + 6);
    CHECK(!strcmp(mui_label_text(ui_main_status), "pressed"));
    CHECK(mui_slider_value(ui_main_level) == 6);

    /* A name that no script has is still yours. */
    click(ui_main_ext);
    CHECK(g_hook == 1 && g_count == 1);

    /* An event that the firmware raises. */
    const int32_t code = 42;
    CHECK(muis_call("alarm_raised", "vi", &code));
    CHECK(g_count == 2 && g_reports[1] == 42);
    CHECK(!strcmp(mui_label_text(ui_main_status), "alarm"));

    /* A screen with no script runs the root's handlers. */
    CHECK(ui_show("plain"));
    click(ui_plain_only);
    CHECK(g_count == 3 && g_reports[2] == 41);    /* loaded as 40 */
    CHECK(g_stored == 41);

    /* A tap on a label reaches the handler of the panel around it. */
    click(ui_plain_hint);
    CHECK(g_count == 4 && g_reports[3] == 42);
    g_count = 3;                                  /* the steps below count from here */

    /* Another screen with a script of its own, and an element of the same id. */
    CHECK(ui_show("main"));
    click(ui_main_next);
    CHECK(ui_second_mark != NULL);
    click(ui_second_mark);
    click(ui_second_mark);
    CHECK(g_count == 5 && g_reports[3] == 1002 && g_reports[4] == 1003);
    CHECK(!strcmp(mui_label_text(ui_second_status), "two"));

    /* event_source() and event_stop(): the panel around the label doesn't hear the tap. */
    click(ui_second_tip);
    CHECK(g_count == 6 && g_reports[5] == 8);
    g_count = 5;                                  /* the steps below count from here */

    /* A list box and a scroll view: a script picks a row, a tap picks another, and a button inside the view gets its click. */
    click(ui_second_pick);
    CHECK(g_count == 6 && g_reports[5] == 303);
    click(ui_second_rows);
    CHECK(g_count == 7 && g_reports[6] == 202);    /* rows are 6 pixels with no font, so this is the third */
    click(ui_second_inner);
    CHECK(g_count == 8 && g_reports[7] == 400);
    click(ui_second_all);                         /* the second radio button cleared the first */
    CHECK(g_count == 9 && g_reports[8] == 601217);
    g_count = 5;

    /* A bind statement, find(), remove(), animate(), a timer, and back(). */
    CHECK(!strcmp(mui_label_text(ui_second_copy), "often"));
    click(ui_second_more);
    CHECK(!mui_obj_valid(ui_second_gone));
    CHECK(g_count == 5);                            /* the timer isn't due yet */
    for (int i = 0; i < 20; i++) ui_tick(20);
    CHECK(g_count == 6 && g_reports[5] == 7);
    CHECK(ui_main_go != NULL && ui_second_more == NULL);
    CHECK(muis_fault == MUIS_OK);
    printf("ok\n");
    return 0;
}
