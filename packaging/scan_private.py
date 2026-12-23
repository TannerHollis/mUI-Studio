#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Looks for private data in a package: build paths, user names, e-mail addresses, and PDB paths.

    py -3.12 packaging/scan_private.py out/package/mUI-Studio-0.1.0-windows-x64.zip [extra words...]

It reads the files that Studio makes (the programs, the example, and the texts) as bytes, and as
UTF-16 too, and prints each hit with its file. It skips the DLLs of Qt and Microsoft, because
they name the folders where their makers built them. It exits with 1 if it finds anything. The words
that you give, such as your user name, are searched for in addition. With --all it reads every file.
"""
import re
import sys
import zipfile

WORDS = [r"[A-Za-z]:[\\/]Users[\\/]", r"OneDrive", r"AppData", r"/home/", r"/Users/", r"D:\\a\\", r"runner",
         r"\.pdb\b", r"@gmail\.", r"scratchpad", r"\.claude"]


def main():
    args = [a for a in sys.argv[1:] if a != "--all"]
    every = "--all" in sys.argv
    path = args[0]
    words = WORDS + [re.escape(w) for w in args[1:]]
    rx = re.compile(b"(?i)[ -~]{0,50}(?:" + "|".join(words).encode() + b")[ -~]{0,60}")
    rx16 = [re.compile(("(?i)(?:" + "|".join(words) + ")").encode("utf-16-le"))]
    found = 0
    z = zipfile.ZipFile(path)
    for n in z.namelist():
        base = n.rsplit("/", 1)[-1].lower()
        if not every and (n.count("/") > 1 and n.rsplit("/", 2)[-2] in ("platforms", "styles", "imageformats", "iconengines")
                          or base.startswith(("qt6", "msvcp", "vcruntime", "concrt"))) or base == "qt-third-party.txt":
            continue
        b = z.read(n)
        hits = {m.group(0) for m in rx.finditer(b)}
        if rx16[0].search(b):
            hits.add(b"(UTF-16 match)")
        for h in sorted(hits)[:6]:
            print("%s: %s" % (n.split("/", 1)[-1], h.decode("latin1")[:150]))
        found += len(hits)
    print("%d files, %d hits" % (len(z.namelist()), found))
    sys.exit(1 if found else 0)


main()
