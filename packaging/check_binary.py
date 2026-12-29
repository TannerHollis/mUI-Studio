#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Checks which shared libraries a Studio program needs, and fails if there are more than it may.

    py -3.12 packaging/check_binary.py out/static/mui-studio.exe
    python3 packaging/check_binary.py out/static/mui-studio

Windows (a PE file): every DLL that it imports, also at load time, must be one of Windows: an api-ms-win or ext-ms
name, or a file in the System32 folder of the machine that runs the check (on another system, only the names of
Qt and of Microsoft's C and C++ runtime are refused). Linux (an ELF file): each needed library must be in ALLOWED_LINUX,
which are the C library and the display libraries of the system. It also prints the newest version of glibc that the
program asks for. Exit code 0 means the program is as it should be.
"""
import os
import re
import struct
import subprocess
import sys

# What a Linux program may need from the system. Everything else is linked in.
ALLOWED_LINUX = {
    "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1", "ld-linux-x86-64.so.2",
    "libxcb.so.1", "libX11.so.6", "libX11-xcb.so.1", "libxkbcommon.so.0", "libxkbcommon-x11.so.0", "libfontconfig.so.1", "libfreetype.so.6",
}
REFUSED_WINDOWS = re.compile(r"^(qt6|qt5|vcruntime|msvcp|concrt|msvcr|libgcc|libstdc\+\+|libwinpthread|ucrtbased)", re.I)


def pe_imports(path):
    data = open(path, "rb").read()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise ValueError("not a PE file")
    nsec, = struct.unpack_from("<H", data, pe + 6)
    optsize, = struct.unpack_from("<H", data, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", data, opt)
    dirs = opt + (112 if magic == 0x20B else 96)
    secs = []
    for i in range(nsec):
        s = opt + optsize + i * 40
        vsize, va, rawsize, raw = struct.unpack_from("<IIII", data, s + 8)
        secs.append((va, max(vsize, rawsize), raw))

    def off(rva):
        for va, size, raw in secs:
            if va <= rva < va + size:
                return rva - va + raw
        raise ValueError("bad RVA")

    def cstr(rva):
        o = off(rva)
        return data[o:data.index(b"\0", o)].decode("latin1")

    names = []
    rva, size = struct.unpack_from("<II", data, dirs + 1 * 8)      # import table
    while rva:
        o = off(rva)
        name_rva = struct.unpack_from("<I", data, o + 12)[0]
        if not name_rva:
            break
        names.append(("load", cstr(name_rva)))
        rva += 20
    rva, size = struct.unpack_from("<II", data, dirs + 13 * 8)     # delay-load table
    while rva:
        o = off(rva)
        attrs, name_rva = struct.unpack_from("<II", data, o)
        if not name_rva:
            break
        names.append(("delay", cstr(name_rva)))
        rva += 32
    return names


def check_pe(path):
    system32 = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
    here = os.name == "nt"
    bad = 0
    for kind, name in pe_imports(path):
        low = name.lower()
        ok = not REFUSED_WINDOWS.match(low) and (low.startswith(("api-ms-win-", "ext-ms-")) or not here or os.path.exists(os.path.join(system32, name)))
        print("%-6s %-44s %s" % (kind, name, "ok" if ok else "NOT A WINDOWS SYSTEM DLL"))
        bad += not ok
    return bad


MAX_GLIBC = tuple(int(x) for x in os.environ.get("STUDIO_MAX_GLIBC", "2.35").split("."))   # what the docs promise (Ubuntu 22.04); a build that needs more fails.
# STUDIO_MAX_GLIBC lets you try the scripts on a newer system; a release never sets it.


def check_elf(path):
    needed = re.findall(r"\(NEEDED\)\s+Shared library: \[(.+?)\]", subprocess.run(["readelf", "-d", path], capture_output=True, text=True, check=True).stdout)
    bad = 0
    for n in needed:
        ok = n in ALLOWED_LINUX
        print("needs  %-34s %s" % (n, "ok" if ok else "NOT ALLOWED"))
        bad += not ok
    syms = subprocess.run(["readelf", "--dyn-syms", "-W", path], capture_output=True, text=True, check=True).stdout
    glibc = sorted({tuple(int(x) for x in v.split(".")) for v in re.findall(r"@GLIBC_(\d+(?:\.\d+)+)", syms)})
    print("glibc: the program needs version %s or newer" % (".".join(map(str, glibc[-1])) if glibc else "(none)"))
    if glibc and glibc[-1] > MAX_GLIBC:
        print("TOO NEW: the docs say glibc %s or newer is enough. Build on the oldest runner." % ".".join(map(str, MAX_GLIBC)))
        bad += 1
    other = sorted(set(re.findall(r"@(GLIBCXX_[\d.]+|CXXABI_[\d.]+|GCC_[\d.]+)", syms)))
    if other:
        print("NOT LINKED IN: the program asks the system for", ", ".join(other))
        bad += 1
    return bad


def main():
    path = sys.argv[1]
    head = open(path, "rb").read(4)
    bad = check_elf(path) if head == b"\x7fELF" else check_pe(path)
    print("%s: %s" % (os.path.basename(path), "only what it may need" if not bad else "%d problem(s)" % bad))
    sys.exit(1 if bad else 0)


main()
