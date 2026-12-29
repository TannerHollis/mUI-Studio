/* SPDX-License-Identifier: GPL-3.0-only */
/* On Windows, the baker inside Studio opens files by UTF-8 names, as it does on Linux. The Windows functions that take a
 * narrow name read it in the code page of the system, so a project in a folder like C:\Users\Zoë\日本 couldn't be baked
 * or packed. CMake includes this header first in the sources of the baker, so that their calls of `fopen` (the baker and
 * LodePNG) and of `CreateFileA` (libschrift) come here. */
#ifndef STUDIO_UTF8_FOPEN_H
#define STUDIO_UTF8_FOPEN_H
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <stdio.h>
#include <windows.h>

FILE *studio_fopen_utf8(const char *path, const char *mode);
HANDLE studio_createfile_utf8(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
                              DWORD flags, HANDLE templateFile);
#define fopen studio_fopen_utf8
#define CreateFileA studio_createfile_utf8
#endif
#endif
