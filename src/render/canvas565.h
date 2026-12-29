// SPDX-License-Identifier: GPL-3.0-only
/* Draws a compiled screen with the library built for RGB565, so that the canvas
 * blends as a 16-bit device does.
 *
 * The canvas links the library as ARGB8888. The library picks its pixel format
 * when it compiles, so this second build is a static library of its own. CMake
 * gives all of its names the prefix `c565_` (see tools/symtool.cpp), so that they
 * can't collide with the first copy. Only this function keeps its name. */
#ifndef STUDIO_CANVAS565_H
#define STUDIO_CANVAS565_H

#include <stdint.h>

#include "mui/mui_rt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What `studio_canvas565()` draws with. */
typedef struct {
    int width, height;
    const char *style;                  /* a `mui_style_...` name; NULL is the dark style */
    const mui_font_t *font;             /* the default font */
    mui_rt_resolve_t resolve;           /* images and fonts by name */
    void *user;                         /* what `resolve` gets */
} studio_canvas565_t;

/* Draws the screen into `pixels`, which holds `width * height` RGB565 values.
 * Returns 0 if the library can't start or can't load the screen. */
int studio_canvas565(const studio_canvas565_t *canvas, const uint8_t *screen, uint32_t size, uint16_t *pixels);

#ifdef __cplusplus
}
#endif
#endif
