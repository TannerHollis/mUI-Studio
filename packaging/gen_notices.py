#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Writes packaging/licenses/QT-THIRD-PARTY.txt from the attribution files of the Qt sources.

Run it when the Qt version changes, with the folder of the Qt sources of that version:

    py -3.12 packaging/gen_notices.py C:/Qt/6.9.0/Src

It lists every third-party part that Qt Core, Qt Gui, Qt Widgets, Qt Svg, and the Windows and
Linux (xcb) platform plugins can contain, each with its copyright lines and license text, as Qt records
them. It leaves out the parts that only other platforms, Qt's tests, and its tools use.
"""
import json
import pathlib
import sys

# The folders of the Qt sources that hold attribution files, and what is left out of them.
FOLDERS = [
    "qtbase/src/3rdparty",
    "qtbase/src/corelib",
    "qtbase/src/gui",
    "qtbase/src/plugins/platforms/windows",
    "qtbase/src/plugins/platforms/xcb",
    "qtsvg/src/svg",
]
SKIP_PARTS = {          # these are used by other platforms, by Qt's tests, or are not code
    "android", "gradle", "wasm", "libpsl", "sqlite", "pixman", "dbus",
    "cocoa", "testlib", "testinternal", "opengl",
}
SKIP_IDS = {"qeventdispatcher_cf"}


def entries(root: pathlib.Path):
    for folder in FOLDERS:
        for f in sorted((root / folder).rglob("qt_attribution.json")):
            rel = f.relative_to(root).parts
            if SKIP_PARTS.intersection(rel):
                continue
            data = json.loads(f.read_text(encoding="utf8"), strict=False)
            for e in data if isinstance(data, list) else [data]:
                if e.get("Id") in SKIP_IDS or not e.get("License"):
                    continue
                yield f.parent, e


def lines(value):
    if isinstance(value, list):
        return [str(v) for v in value]
    return [str(value)] if value else []


def main():
    root = pathlib.Path(sys.argv[1])
    licenses = root / "qtbase" / "LICENSES"
    out = ["Third-party parts of Qt 6.9.0 that the Qt code inside mUI Studio can contain",
           "",
           "Qt Core, Qt Gui, Qt Widgets, Qt Svg, and the Windows and Linux platform plugins include the following",
           "parts. This list comes from the attribution files of the Qt sources. A part is listed",
           "when Qt records it for these modules, so a part that your copy of Qt was configured",
           "without can still be listed.",
           "", "=" * 78]
    seen = set()
    for folder, e in entries(root):
        key = (e.get("Id") or e["Name"], folder.name)
        if key in seen:
            continue
        seen.add(key)
        out += ["", e["Name"], "-" * len(e["Name"])]
        if e.get("Version"):
            out.append("Version: %s" % e["Version"])
        if e.get("Homepage"):
            out.append("Homepage: %s" % e["Homepage"])
        out.append("Used in: %s" % " ".join(lines(e.get("QtUsage"))))
        out.append("License: %s" % e["License"])
        for c in lines(e.get("Copyright")):
            out.append(c)
        text = None
        if e.get("LicenseFile"):
            p = folder / e.get("Path", "") / e["LicenseFile"]
            if not p.is_file():
                p = folder / e["LicenseFile"]
            if p.is_file():
                text = p.read_text(encoding="utf8", errors="replace")
        if text is None and e.get("LicenseId"):
            ids = [i.strip() for i in e["LicenseId"].replace(" OR ", " AND ").split(" AND ")]
            parts = [(licenses / (i + ".txt")) for i in ids]
            if all(q.is_file() for q in parts):
                text = "\n\n".join(q.read_text(encoding="utf8", errors="replace").strip() for q in parts)
        if text is None:       # the part ships its own license file
            for name in ("LICENSE", "COPYRIGHT.txt"):
                if (folder / name).is_file():
                    text = (folder / name).read_text(encoding="utf8", errors="replace")
                    break
        if text is None:
            sys.exit("no license text for %s in %s" % (e["Name"], folder))
        out += ["", text.strip(), "", "=" * 78]
    dest = pathlib.Path(__file__).parent / "licenses" / "QT-THIRD-PARTY.txt"
    dest.parent.mkdir(exist_ok=True)
    dest.write_text("\n".join(out) + "\n", encoding="utf8", newline="\n")
    print("%s: %d parts, %d bytes" % (dest, len(seen), dest.stat().st_size))


if __name__ == "__main__":
    main()
