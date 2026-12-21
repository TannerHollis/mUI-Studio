// SPDX-License-Identifier: GPL-3.0-only
#include "canvas565.h"

#include <stdlib.h>
#include <string.h>

static const mui_rt_tag_t *const g_tags[] = {
    &mui_rt_tag_mui,      &mui_rt_tag_panel,    &mui_rt_tag_label,     &mui_rt_tag_button,
    &mui_rt_tag_checkbox, &mui_rt_tag_toggle,   &mui_rt_tag_slider,    &mui_rt_tag_progress,
    &mui_rt_tag_separator, &mui_rt_tag_textfield, &mui_rt_tag_image,   &mui_rt_tag_row,
    &mui_rt_tag_column,   &mui_rt_tag_grid,     &mui_rt_tag_tabview,   &mui_rt_tag_tab,
    &mui_rt_tag_keyboard, &mui_rt_tag_dialog,   &mui_rt_tag_listbox,   &mui_rt_tag_scrollview,
    &mui_rt_tag_combobox, &mui_rt_tag_roller,   &mui_rt_tag_radio,     &mui_rt_tag_textarea,
    &mui_rt_tag_arc,      &mui_rt_tag_spinner,  &mui_rt_tag_scrollbar, &mui_rt_tag_chart,
};

static uint16_t *g_frame;
static int g_w, g_h;

static void flush_nothing(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
}

static int prepare(int w, int h)
{
    if (g_frame && w == g_w && h == g_h) return 1;
    if (g_frame) {
        mui_deinit();
        free(g_frame);
        g_frame = NULL;
    }
    uint16_t *frame = (uint16_t *)calloc((size_t)w * (size_t)h, sizeof *frame);
    if (!frame) return 0;
    mui_display_t d;
    memset(&d, 0, sizeof d);
    d.width = (int16_t)w;
    d.height = (int16_t)h;
    d.band_lines = 1;
    d.flush = flush_nothing;
    d.framebuffer = (uint8_t *)frame;
    if (!mui_init(&d)) {
        free(frame);
        return 0;
    }
    mui_rt_register(g_tags, (uint8_t)(sizeof g_tags / sizeof g_tags[0]));
    mui_rt_set_preview(true);       /* draw every dialog open, as the canvas does */
    g_frame = frame;
    g_w = w;
    g_h = h;
    return 1;
}

int studio_canvas565(const studio_canvas565_t *canvas, const uint8_t *screen, uint32_t size, uint16_t *pixels)
{
    if (!prepare(canvas->width, canvas->height)) return 0;
    mui_rt_set_resolver(canvas->resolve, canvas->user);
    const char *style = canvas->style ? canvas->style : "";
    if (!strcmp(style, "mui_style_light")) mui_style_light();
    else if (!strcmp(style, "mui_style_mono")) mui_style_mono();
    else if (!strcmp(style, "mui_style_mui_light")) mui_style_mui_light();
    else if (!strcmp(style, "mui_style_mui_dark")) mui_style_mui_dark();
    else mui_style_dark();
    mui_style()->font = canvas->font;

    mui_rt_error_t err;
    memset(&err, 0, sizeof err);
    const mui_asset_t asset = MUI_ASSET_MEM(screen);
    mui_rt_doc_t *doc = mui_rt_load_screen(mui_screen(), &asset, size, &err);
    mui_obj_set_size(mui_screen(), (int16_t)g_w, (int16_t)g_h);
    mui_invalidate_all();
    mui_refresh();
    memcpy(pixels, g_frame, (size_t)g_w * (size_t)g_h * sizeof *pixels);
    if (doc) mui_rt_unload(doc);
    return doc != NULL;
}
