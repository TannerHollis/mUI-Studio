/* SPDX-License-Identifier: Apache-2.0 */
/* A widget that sizes itself to its text gets that size again when the text arrives,
 * unless the screen fixed the size. */
static void ui_fit(mui_obj_t *o, int fixed_w, int fixed_h, int extra_w, int extra_h, const char *text)
{
    const mui_font_t *font = mui_obj_style(o)->font;
    mui_rect_t r = mui_obj_screen_rect(o);
    int w = fixed_w ? r.w : mui_text_width(font, text) + extra_w;
    int h = fixed_h ? r.h : mui_font_height(font) + extra_h;
    mui_obj_set_size(o, (int16_t)w, (int16_t)h);
}

