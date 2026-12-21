/* SPDX-License-Identifier: Apache-2.0 */
/* Starts reading `len` bytes at `addr` of external memory into `dst` and returns at
 * once. Then call mui_storage_read_done(). The addresses are the ones in assets.h. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len);

