/* SPDX-License-Identifier: Apache-2.0 */
/* Starts sending a band of pixels to the display and returns at once. When the
 * transfer ends, call mui_display_flush_done(), usually from the DMA interrupt. */
void ui_port_flush(void *ctx, const mui_rect_t *area, const uint8_t *pixels, uint32_t len);

