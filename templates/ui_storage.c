/* SPDX-License-Identifier: Apache-2.0 */
/* The storage driver of your board, for the memories that the CPU can't read.
 * mUI Studio wrote this file once and doesn't change it again. Fill it in, and
 * call `ui_storage_start()` after `mui_init()`, which clears the driver, and
 * before you open the bundle. */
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

bool ui_storage_start(void)
{
    static const mui_storage_t driver = { read_async, NULL, NULL, NULL, 0 };
    return mui_storage_init(&driver, NULL, 4096);
}
