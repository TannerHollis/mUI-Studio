/* SPDX-License-Identifier: Apache-2.0 */
/* TODO: read from your external memory. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx; (void)addr;
    /* qspi_read(addr, dst, len); */
    for (uint32_t i = 0; i < len; i++) ((uint8_t *)dst)[i] = 0;
    mui_storage_read_done();
}

