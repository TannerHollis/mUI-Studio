/* SPDX-License-Identifier: Apache-2.0 */
/* TODO: send one band to the display. A band is `area->h` rows of `MUI_STRIDE(area->w)`
 * bytes. Set the display's window to `area` and start the transfer. */
void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
    /* lcd_set_window(area->x, area->y, area->w, area->h); */
    /* spi_dma_start(pixels, len); */
    mui_display_flush_done();    /* Remove this line when the DMA interrupt calls it. */
}

