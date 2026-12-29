// SPDX-License-Identifier: GPL-3.0-only
// Lists and checks the global symbols that an object file defines. It reads COFF (MSVC, MinGW) and ELF64 (GCC, Clang)
// itself, so the build needs no `nm` or `dumpbin`.
//
//   symtool rename <prefix> <keep> <out.h> @objects.txt   writes `#define name prefix##name` for every global name
//   symtool check  <prefix> <keep> @objects.txt           fails if an object defines a global name without the prefix
//
// The canvas of an RGB565 project draws with a second copy of the library. This makes the copy's names its own,
// from what the compiler really produced, so that nothing is kept by hand and a missed name stops the build.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

using Bytes = std::vector<unsigned char>;

uint32_t u16(const Bytes &b, size_t o) { return o + 2 <= b.size() ? b[o] | (b[o + 1] << 8) : 0; }
uint32_t u32(const Bytes &b, size_t o) { return o + 4 <= b.size() ? u16(b, o) | (u16(b, o + 2) << 16) : 0; }
uint64_t u64(const Bytes &b, size_t o) { return u32(b, o) | (uint64_t(u32(b, o + 4)) << 32); }

bool readFile(const std::string &path, Bytes &out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

std::string cstr(const Bytes &b, size_t o)
{
    std::string s;
    while (o < b.size() && b[o]) s += char(b[o++]);
    return s;
}

// The global names that a COFF object defines.
bool coff(const Bytes &b, std::set<std::string> &names, std::set<std::string> &strong)
{
    size_t symOff, symCount, entry = 18;
    bool big = u16(b, 0) == 0 && u16(b, 2) == 0xFFFF;
    if (big) { symOff = u32(b, 48); symCount = u32(b, 52); entry = 20; }
    else     { symOff = u32(b, 8);  symCount = u32(b, 12); }
    const size_t strings = symOff + symCount * entry;
    const size_t sections = big ? 56 : 20 + u16(b, 16);          // the first section header
    if (strings > b.size()) return false;
    for (size_t i = 0; i < symCount; ++i) {
        const size_t o = symOff + i * entry;
        const unsigned aux = b[o + (big ? 19 : 17)];
        const unsigned storage = b[o + (big ? 18 : 16)];
        const uint32_t section = big ? u32(b, o + 12) : u16(b, o + 12);
        const uint32_t value = u32(b, o + 8);
        std::string name = u32(b, o) == 0 ? cstr(b, strings + u32(b, o + 4)) : std::string((const char *)&b[o], strnlen((const char *)&b[o], 8));
        if (storage == 2 && (section != 0 || value != 0) && section < 0xFFFF0000u) {
            names.insert(name);
            // A COMDAT section (IMAGE_SCN_LNK_COMDAT) is one that the linker merges with equal ones from other objects.
            const bool comdat = section != 0 && (u32(b, sections + (section - 1) * 40 + 36) & 0x1000) != 0;
            if (!comdat) strong.insert(name);
        }
        i += aux;
    }
    return true;
}

// The same for an ELF64 little-endian object.
bool elf(const Bytes &b, std::set<std::string> &names, std::set<std::string> &strong)
{
    if (b.size() < 64 || b[4] != 2 || b[5] != 1) return false;
    const uint64_t shoff = u64(b, 0x28);
    const size_t shentsize = u16(b, 0x3A), shnum = u16(b, 0x3C);
    for (size_t s = 0; s < shnum; ++s) {
        const size_t sh = shoff + s * shentsize;
        if (u32(b, sh + 4) != 2) continue;                       // SHT_SYMTAB
        const uint64_t off = u64(b, sh + 0x18), size = u64(b, sh + 0x20);
        const size_t link = u32(b, sh + 0x28);
        const uint64_t strOff = u64(b, shoff + link * shentsize + 0x18);
        for (uint64_t o = off; o + 24 <= off + size; o += 24) {
            const unsigned info = b[o + 4];
            const unsigned bind = info >> 4, type = info & 15;
            const uint32_t shndx = u16(b, o + 6);
            if ((bind != 1 && bind != 2) || shndx == 0 || type == 3 || type == 4) continue;   // global or weak, defined, not a section or file
            names.insert(cstr(b, strOff + u32(b, o)));
            if (bind == 1) strong.insert(cstr(b, strOff + u32(b, o)));          // a weak name is merged with equal ones
        }
        return true;
    }
    return false;
}

bool names(const std::string &path, std::set<std::string> &out, std::set<std::string> &strong)
{
    Bytes b;
    if (!readFile(path, b)) { std::fprintf(stderr, "symtool: can't read %s\n", path.c_str()); return false; }
    const bool ok = (b.size() > 4 && !std::memcmp(b.data(), "\x7f" "ELF", 4)) ? elf(b, out, strong) : coff(b, out, strong);
    if (!ok) std::fprintf(stderr, "symtool: %s isn't an object file that I know\n", path.c_str());
    return ok;
}

bool identifier(const std::string &s)
{
    if (s.empty() || (s[0] >= '0' && s[0] <= '9')) return false;
    for (char c : s)
        if (!(c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    return true;
}

// The names that the compiler and the C library's headers define in every object that uses them: MSVC puts the stdio
// functions in the headers as inline code, and names constants by content. The linker merges equal ones, so they can't
// collide, and the library can't use these names. A name that starts with an underscore belongs to the implementation.
bool system(const std::string &s)
{
    static const std::set<std::string> stdio = { "printf", "fprintf", "sprintf", "snprintf", "vprintf", "vfprintf", "vsprintf",
                                                 "vsnprintf", "scanf", "fscanf", "sscanf", "vscanf", "vfscanf", "vsscanf" };
    return s[0] == '_' || stdio.count(s) ||
           s[0] == '?' || s.rfind("__real@", 0) == 0 || s.rfind("__xmm@", 0) == 0 || s.rfind("__ymm@", 0) == 0 || s.rfind("__imp_", 0) == 0;
}

// Names that C source can't produce: the mangled names of string literals and static locals of inline functions, and
// the constants that the compiler pools. They are not the library's own, so they are not listed or checked.
bool generated(const std::string &s)
{
    return s[0] == '?' || s.rfind("__real@", 0) == 0 || s.rfind("__xmm@", 0) == 0 || s.rfind("__ymm@", 0) == 0 || s.rfind("__imp_", 0) == 0;
}

bool objects(const char *arg, std::vector<std::string> &list)
{
    if (arg[0] != '@') { list.push_back(arg); return true; }
    std::ifstream f(arg + 1);
    if (!f) { std::fprintf(stderr, "symtool: can't read %s\n", arg + 1); return false; }
    for (std::string line; std::getline(f, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty()) list.push_back(line);
    }
    return true;
}

}  // namespace

int main(int argc, char **argv)
{
    const std::string mode = argc > 1 ? argv[1] : "";
    const bool rename = mode == "rename";
    if ((rename && argc != 6) || (mode == "check" && argc != 5) || (!rename && mode != "check")) {
        std::fprintf(stderr, "usage: symtool rename <prefix> <keep> <out.h> @objects | symtool check <prefix> <keep> @objects\n");
        return 2;
    }
    const std::string prefix = argv[2], keep = argv[3];
    std::vector<std::string> files;
    if (!objects(argv[rename ? 5 : 4], files) || files.empty()) return 2;
    std::set<std::string> defined, strong;
    for (const auto &f : files)
        if (!names(f, defined, strong)) return 2;
    // A leading underscore is what 32-bit Windows and macOS add to a C name; the source doesn't have it.
    if (rename) {
        std::string text = "/* Generated by symtool from the objects of the library. Don't edit. */\n#pragma once\n";
        size_t n = 0;
        for (const auto &s : defined) {
            if (s == keep || !identifier(s) || system(s) || s.rfind(prefix, 0) == 0) continue;
            text += "#define " + s + " " + prefix + s + "\n";
            ++n;
        }
        std::ofstream(argv[4], std::ios::binary) << text;
        std::printf("symtool: %zu names get the prefix %s\n", n, prefix.c_str());
        return n ? 0 : 1;
    }
    int bad = 0;
    size_t made = 0;
    for (const auto &s : defined) {
        if (s == keep || s.rfind(prefix, 0) == 0) continue;
        if (generated(s)) { ++made; continue; }
        if (system(s)) {
            // These names are left alone because the compiler or its headers define them, in sections that the linker merges
            // with equal ones. If the library's own code defined one of them for real, it would collide, so that fails.
            if (!strong.count(s)) { std::printf("symtool: left alone, merged by the linker: %s\n", s.c_str()); continue; }
            std::fprintf(stderr, "symtool: the library defines the system-like name %s itself (not as a merged definition)\n", s.c_str());
            ++bad;
            continue;
        }
        std::fprintf(stderr, "symtool: the canvas library defines the name %s without the prefix %s\n", s.c_str(), prefix.c_str());
        ++bad;
    }
    if (bad) return 1;
    std::printf("symtool: all %zu global names are renamed (%zu more are made by the compiler)\n", defined.size(), made);
    return 0;
}
