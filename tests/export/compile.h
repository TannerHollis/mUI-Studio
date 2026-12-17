/* Compiles a screen the way Studio does, and loads it the way a device does. */
#ifndef TWIN_COMPILE_H
#define TWIN_COMPILE_H

#include <mui/mui_bundle.h>

static uint8_t *compile_screen(const char *text, size_t len, uint32_t *size)
{
    uint8_t *out = NULL;
    char why[96];
    if (!mui_bundle_compile_screen(text, len, &out, size, why)) {
        fprintf(stderr, "compile failed: %s\n", why);
        exit(1);
    }
    return out;
}

static mui_rt_doc_t *load_screen(const char *text, size_t len, mui_rt_error_t *error)
{
    uint32_t size;
    const mui_asset_t asset = MUI_ASSET_MEM(compile_screen(text, len, &size));
    return mui_rt_load_screen(mui_screen(), &asset, size, error);
}

#endif
