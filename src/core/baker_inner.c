/* SPDX-License-Identifier: GPL-3.0-only */
/* The baker of the mUI repository, as a function of Studio: the same sources as the `mui_bake` program, each included
 * here so that CMake can give them settings that the build tool doesn't get:
 *  - `main` is renamed, so that this is a function, and
 *  - on Windows the files open by UTF-8 names (utf8_fopen.h).
 * CMake gives MUI_BAKE_C, MUI_LODEPNG_C and MUI_SCHRIFT_C the paths of the sources. See BakerHook.cpp. */
#include "utf8_fopen.h"
#define main mui_bake_main
#include MUI_BAKE_C
#undef main
#include MUI_LODEPNG_C
#include MUI_SCHRIFT_C
