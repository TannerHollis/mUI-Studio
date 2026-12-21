/* SPDX-License-Identifier: Apache-2.0 */
/* The storage driver of your board, for the memories that the CPU can't read.
 * mUI Studio wrote this file once and doesn't change it again. Fill it in, and
 * set `mui_config_t.storage` to `&ui_storage` before you call `mui_begin()`. */
#include "mui/mui.h"

static void read_async(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    (void)addr;
    (void)dst;
    (void)len;
    /* TODO: start reading `len` bytes at `addr` into `dst`. When they have
     * arrived, call mui_storage_read_done(). */
    mui_storage_read_failed();
}

const mui_storage_t ui_storage = { read_async, NULL, NULL, NULL, 0 };
