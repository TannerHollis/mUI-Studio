/* Draws one screen of an exported project in the format of its display, and writes the framebuffer to a file.
 *
 * Studio builds this program with the exported code and the library for "Check against device". It stands in for
 * the board: it keeps the memories of the project in files and in memory, and it takes the pixels that the library
 * draws instead of sending them to a display.
 *
 *   device_check <frame.raw> <screen> [<memory> ...]
 *
 * A memory is `m:<base>:<size>:<file>` for one that the CPU reads (Studio reserves the same addresses, so that the
 * exported code can read them), or `e:<base>:<file>` for one that a storage hook reads. The frame is 32-bit ARGB, the
 * same for every display format, so that Studio reads each format the same way. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include "assets.h"
#include "ui.h"
#include "ui_hooks.h"
#include "mgs.h"
#include "ui_port.h"

static uint32_t g_frame[(MG_STRIDE(MG_PROJECT_WIDTH) * MG_PROJECT_HEIGHT + 3) / 4];

/* The expansion of the 5 and 6-bit channels, and the gray levels, are the ones that Studio's canvas uses. */
static void write_frame(FILE *f)
{
    static uint32_t out[MG_PROJECT_WIDTH * MG_PROJECT_HEIGHT];
    const uint8_t *fb = (const uint8_t *)g_frame;
    for (int y = 0; y < MG_PROJECT_HEIGHT; y++) {
        for (int x = 0; x < MG_PROJECT_WIDTH; x++) {
            uint32_t c = 0;
#if MG_CFG_FORMAT == MG_FMT_ARGB8888
            c = ((const uint32_t *)g_frame)[y * MG_PROJECT_WIDTH + x];
#elif MG_CFG_FORMAT == MG_FMT_RGB888
            const uint8_t *p = fb + (y * MG_PROJECT_WIDTH + x) * 3;
            c = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
#elif MG_CFG_FORMAT == MG_FMT_RGB565
            uint16_t v = ((const uint16_t *)g_frame)[y * MG_PROJECT_WIDTH + x];
#if MG_CFG_RGB565_SWAP
            v = (uint16_t)((v << 8) | (v >> 8));
#endif
            const uint32_t r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            c = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#elif MG_CFG_FORMAT == MG_FMT_GRAY8
            const uint32_t v = fb[y * MG_STRIDE(MG_PROJECT_WIDTH) + x];
            c = (v << 16) | (v << 8) | v;
#elif MG_CFG_FORMAT == MG_FMT_GRAY4
            const uint8_t byte = fb[y * MG_STRIDE(MG_PROJECT_WIDTH) + x / 2];
            const uint32_t v = (uint32_t)((x % 2 ? byte & 15 : byte >> 4) * 17);
            c = (v << 16) | (v << 8) | v;
#elif MG_CFG_FORMAT == MG_FMT_MONO1
            const int on = (fb[y * MG_STRIDE(MG_PROJECT_WIDTH) + x / 8] >> (7 - x % 8)) & 1;
            c = on ? 0xFFFFFFu : 0u;
#else
#error "The device check doesn't know this display format."
#endif
            out[y * MG_PROJECT_WIDTH + x] = 0xFF000000u | (c & 0xFFFFFFu);
        }
    }
    (void)fb;
    fwrite(out, sizeof out, 1, f);
}

/* ------------------------------------------------------------------------------------------ memories */

typedef struct {
    uint32_t base;
    FILE *file;
} ext_t;

static ext_t g_ext[8];
static int g_ext_count;

/* Reserves the addresses of a memory that the CPU reads, and fills it from its file. */
static int map_memory(uint32_t base, uint32_t size, const char *path)
{
    void *p;
#ifdef _WIN32
    p = VirtualAlloc((LPVOID)(uintptr_t)base, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    p = mmap((void *)(uintptr_t)base, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) p = NULL;
#endif
    if (!p || (uintptr_t)p != base) {
        fprintf(stderr, "can't reserve the addresses 0x%08x to 0x%08x for a memory that the program reads\n", base, base + size);
        return 0;
    }
    FILE *f = fopen(path, "rb");
    if (f) {
        const size_t n = fread(p, 1, size, f);
        (void)n;
        fclose(f);
    }
    return 1;
}

static int add_memory(const char *spec)
{
    unsigned base = 0, size = 0;
    char path[1024];
    if (sscanf(spec, "m:%x:%u:%1023[^\n]", &base, &size, path) == 3) return map_memory(base, size, path);
    if (sscanf(spec, "e:%x:%1023[^\n]", &base, path) == 2 && g_ext_count < 8) {
        g_ext[g_ext_count].base = base;
        g_ext[g_ext_count].file = fopen(path, "rb");
        g_ext_count++;
        return 1;
    }
    fprintf(stderr, "can't read the memory %s\n", spec);
    return 0;
}

/* ------------------------------------------------------------------------------------------ the board */

static void on_log(const char *text) { fputs(text, stderr); }

void ui_port_flush(void *ctx, const mg_rect_t *area, const uint8_t *pixels, uint32_t len)
{
    (void)ctx; (void)area; (void)pixels; (void)len;
}

void ui_port_idle(void *ctx) { (void)ctx; }

/* Reads from the file of the memory with the highest base that is not above the address. */
void ui_port_read(void *ctx, uint32_t addr, void *dst, uint32_t len)
{
    (void)ctx;
    memset(dst, 0, len);
    int best = -1;
    for (int i = 0; i < g_ext_count; i++)
        if (g_ext[i].file && addr >= g_ext[i].base && (best < 0 || g_ext[i].base > g_ext[best].base)) best = i;
    if (best >= 0) {
        fseek(g_ext[best].file, (long)(addr - g_ext[best].base), SEEK_SET);
        if (fread(dst, 1, len, g_ext[best].file) == 0) memset(dst, 0, len);
    }
    mg_storage_read_done();
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: device_check <frame.raw> <screen> [<memory> ...]\n");
        return 2;
    }
    for (int i = 3; i < argc; i++)
        if (!add_memory(argv[i])) return 1;

    mg_display_t d;
    memset(&d, 0, sizeof d);
    d.width = MG_PROJECT_WIDTH;
    d.height = MG_PROJECT_HEIGHT;
    d.framebuffer = (uint8_t *)g_frame;
    mgs_set_log(on_log);
    if (!ui_init(&d)) { fprintf(stderr, "ui_init failed\n"); return 1; }
    if (!ui_show(argv[2])) { fprintf(stderr, "the screen \"%s\" isn't in the exported code\n", argv[2]); return 1; }
    mg_refresh();
    FILE *f = fopen(argv[1], "wb");
    if (!f) { fprintf(stderr, "can't write %s\n", argv[1]); return 1; }
    write_frame(f);
    fclose(f);
    return 0;
}
