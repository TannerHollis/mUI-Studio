/* SPDX-License-Identifier: Apache-2.0 */
void ui_port_display(mui_display_t *d)
{
    d->width = MUI_PROJECT_WIDTH;
    d->height = MUI_PROJECT_HEIGHT;
    d->band_lines = 16;
    d->double_buffer = true;
    d->flush = ui_port_flush;
    d->idle = ui_port_idle;
}
