/* SPDX-License-Identifier: GPL-3.0-only */
#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

/* The name as UTF-16, or NULL if it isn't UTF-8. The caller frees it. */
static wchar_t *wide(const char *s)
{
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof *w);
    if (w) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n);
    return w;
}

FILE *studio_fopen_utf8(const char *path, const char *mode)
{
    wchar_t wmode[16];
    wchar_t *wpath = wide(path);
    if (!wpath || !MultiByteToWideChar(CP_UTF8, 0, mode, -1, wmode, 16)) {
        free(wpath);
        return fopen(path, mode);            /* not UTF-8: as the system takes it */
    }
    FILE *f = _wfopen(wpath, wmode);
    free(wpath);
    return f;
}

HANDLE studio_createfile_utf8(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
                              DWORD flags, HANDLE templateFile)
{
    wchar_t *wpath = wide(path);
    if (!wpath) return CreateFileA(path, access, share, security, disposition, flags, templateFile);
    const HANDLE h = CreateFileW(wpath, access, share, security, disposition, flags, templateFile);
    free(wpath);
    return h;
}
#endif
