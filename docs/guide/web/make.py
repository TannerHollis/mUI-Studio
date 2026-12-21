# SPDX-License-Identifier: Apache-2.0
"""Writes the guide as a website, one page for each chapter. build.py reads the chapters and calls write()."""

from __future__ import annotations

import html
import json
import re
import struct
import time
from pathlib import Path
from urllib.parse import quote

HERE = Path(__file__).resolve().parent
GUIDE = HERE.parent
CODE = "https://github.com/TannerHollis/mUI-Studio"
ADDRESS = "https://tannerhollis.github.io/mUI-Studio/"
ABOUT = "How to draw screens for a microcontroller in mUI Studio, write what they do, and put them on your device."

# Runs before the page is drawn, so that it doesn't flash in the wrong colors.
THEME = "try{var t=localStorage.getItem('mui-theme');if(t)document.documentElement.dataset.theme=t}catch(e){}"

# The logo is the program's own icon.
LOGO = (GUIDE.parent.parent / "resources" / "icon" / "mui-studio.svg").read_text(encoding="utf-8")
LOGO = re.sub(r"<!--.*?-->|<title>.*?</title>", "", LOGO, flags=re.S)
MARK = LOGO.replace(' width="256" height="256"', ' class="mark" aria-hidden="true"')
ICON = "data:image/svg+xml," + quote(" ".join(LOGO.split()))
LIBRARY = "https://tannerhollis.github.io/mUI/"


def plain(text: str) -> str:
    """HTML as text, for the search and for descriptions."""
    text = re.sub(r"<svg.*?</svg>|<wbr>", "", text, flags=re.S)
    text = re.sub(r"</(?:p|li|td|th|tr|div|h\d|pre)>|<br>", " ", text)
    return " ".join(html.unescape(re.sub(r"<[^>]+>", "", text)).split())


def page_of(chapter) -> str:
    """12-porting becomes porting.html, so that an address stays the same when the number changes."""
    return chapter.key.partition("-")[2] + ".html"


def label(chapter) -> str:
    return f"Chapter {chapter.label}" if chapter.label.isdigit() else f"Appendix {chapter.label}"


def part_name(part: str) -> str:
    return part.partition(": ")[2] or part


def unlinked(text: str) -> str:
    return re.sub(r"</?a\b[^>]*>", "", text)


# --- One chapter --------------------------------------------------------------------

def name_rows(body: str) -> str:
    """Gives each row of a table an id made from its first cell, so that the search can lead to it."""
    seen: set[str] = set()

    def name(m: re.Match[str]) -> str:
        words = re.sub(r"[^a-z0-9]+", "-", plain(m.group(2)).lower()).strip("-")[:60].strip("-") or "row"
        unique, n = words, 2
        while unique in seen:
            unique, n = f"{words}-{n}", n + 1
        seen.add(unique)
        return f'<tr id="row-{unique}"><td{m.group(1)}>{m.group(2)}</td>'

    return re.sub(r"<tr><td([^>]*)>(.*?)</td>", name, body, flags=re.S)


def picture(m: re.Match[str], used: dict[str, Path], problem) -> str:
    """An image of the page. Its size in the page keeps the text from jumping while it loads."""
    source = GUIDE / m.group(1)
    if used.setdefault(source.name, source) != source:
        problem(m.group(1), "another image has the same name")
    size = ""
    data = source.read_bytes()[:24]
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        size = ' width="{}" height="{}"'.format(*struct.unpack(">II", data[16:24]))
    return f'<img src="images/{source.name}"{size} loading="lazy"'


def web_body(chapter, chapters, used: dict[str, Path], problem) -> str:
    """The body of a chapter, changed from a part of one long document to a page of its own."""
    pages = {c.key: page_of(c) for c in chapters}
    body = chapter.body.replace(f'id="{chapter.key}--', 'id="')

    def link(m: re.Match[str]) -> str:
        key, _, anchor = m.group(1).partition("--")
        if key not in pages:
            return m.group()
        page = "" if key == chapter.key and anchor else pages[key]
        return f'href="{page}{"#" + anchor if anchor else ""}"'

    body = re.sub(r'href="#([^"]+)"', link, body)
    body = name_rows(body)
    body = re.sub(r'(<h([2-6]) id="([^"]+)">.*?)(</h\2>)',
                  r'\1<a class="here" href="#\3" aria-label="Link to this section">#</a>\4', body, flags=re.S)
    body = re.sub(r"(<table class=.*?</table>)", r'<div class="wide" tabindex="0" role="group" aria-label="Table">\1</div>', body, flags=re.S)
    body = re.sub(r'<img src="([^"]+)"', lambda m: picture(m, used, problem), body)
    return re.sub(r"(<figure>)(<svg.*?</svg>|<img[^>]*>)", r'\1<div class="picture">\2</div>', body, flags=re.S)


def search_entries(chapter, body: str) -> list[list[str]]:
    """What the search knows: [title, place, address, text], for each heading and each row of a table."""
    page, place = page_of(chapter), f"{label(chapter)}, {plain(chapter.title)}"
    entries, title, anchor = [], plain(chapter.title), ""
    pieces = re.split(r'<h([2-6]) id="([^"]+)">(.*?)</h\1>', body, flags=re.S)
    for n in range(0, len(pieces), 4):
        if n:
            anchor = pieces[n - 2]
            title = plain(re.sub(r'<span class="num">.*?</span>|<a class="here".*?</a>', "", pieces[n - 1]))
        text = pieces[n]
        for row, first, rest in re.findall(r'<tr id="([^"]+)"><td[^>]*>(.*?)</td>(.*?)</tr>', text, flags=re.S):
            name, cells = plain(first), [plain(c) for c in re.findall(r"<td[^>]*>(.*?)</td>", rest, flags=re.S)]
            if not re.search(r"[A-Za-z]{2}", name) and cells and cells[0]:  # "24 px" says little without its neighbor
                name = f"{name} {cells.pop(0)}".strip()
            entries.append([name or title, f"{place}: {title}" if anchor else place, f"{page}#{row}", " · ".join(filter(None, cells))])
        text = re.sub(r"<tbody>.*?</tbody>", " ", text, flags=re.S)
        entries.append([title, place, f"{page}#{anchor}" if anchor else page, plain(text)])
    return entries


# --- Pages --------------------------------------------------------------------------

def menu(chapters, current=None) -> str:
    out, part = [], None
    for c in chapters:
        if c.part != part:
            out.append(("</ul>" if part is not None else "") + f'<div class="part">{part_name(c.part)}</div><ul>')
            part = c.part
        here = ' aria-current="page"' if c is current else ""
        out.append(f'<li><a href="{page_of(c)}"{here}><span class="num">{c.label}</span><span>{c.title}</span></a></li>')
    return "".join(out) + f'</ul><p class="library"><a href="{LIBRARY}">The mUI library guide</a></p>'


def frame(title: str, about: str, address: str, content: str, chapters, pdf: str, current=None, kind: str = "", head: str = "") -> str:
    return f'''<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">{head}
<title>{html.escape(title)}</title><meta name="description" content="{html.escape(about)}">
<meta property="og:title" content="{html.escape(title)}"><meta property="og:description" content="{html.escape(about)}">
<link rel="canonical" href="{ADDRESS}{address}"><link rel="icon" href="{ICON}">
<script>{THEME}</script><link rel="stylesheet" href="site.css"><script src="site.js" defer></script></head>
<body class="{kind}"><a class="skip" href="#site-content">Skip to the content</a>
<header class="bar">
<button class="open-menu" type="button" aria-expanded="false" aria-controls="site-menu">Menu</button>
<a class="name" href="index.html" aria-label="The mUI Studio Guide, start page">{MARK}<span>Studio Guide</span></a>
<button class="open-search" type="button">Search<kbd>/</kbd></button>
<nav aria-label="Tools"><a href="{pdf}" download>PDF</a><a class="code-link" href="{CODE}">GitHub</a><button class="theme" type="button">Dark</button></nav>
</header>
<nav id="site-menu" aria-label="Chapters">{menu(chapters, current)}</nav>
<main id="site-content">{content}</main>
<dialog class="search" aria-label="Search the guide"><div class="field"><input type="search" placeholder="Try template, F8, or Ctrl+Z" aria-label="Search the guide" autocomplete="off" spellcheck="false"><button class="close" type="button">Close</button></div><div class="count" role="status"></div><ol class="results"></ol></dialog>
</body></html>
'''


def chapter_page(chapters, n: int, body: str, pdf: str) -> str:
    c = chapters[n]
    sections = "".join(f'<li class="level-{level}"><a href="#{anchor.partition("--")[2]}">{unlinked(shown)}</a></li>'
                       for level, _, shown, anchor in c.headings if level <= 3)
    turn = "".join(f'<a class="{rel}" href="{page_of(chapters[at])}" rel="{rel}"><small>{word}</small>{chapters[at].title}</a>'
                   for at, rel, word in ((n - 1, "prev", "Previous"), (n + 1, "next", "Next")) if 0 <= at < len(chapters))
    content = (f'<article><header><div class="kicker">{label(c)}</div>'
               f'<h1>{c.title}<a class="here" href="{page_of(c)}" aria-label="Link to this chapter">#</a></h1></header>'
               f'<details class="sections-short"><summary>On this page</summary><ul>{sections}</ul></details>{body}'
               f'<nav class="turn" aria-label="Previous and next chapter">{turn}</nav></article>'
               f'<nav class="sections" aria-label="On this page"><div class="title">On this page</div><ul>{sections}</ul></nav>')
    first = re.search(r"<p>(.*?)</p>", body, re.S)
    about = plain(first.group(1)) if first else ABOUT
    return frame(f"{plain(c.title)} - The mUI Studio Guide", about[:200], page_of(c), content, chapters, pdf, c, "chapter")


def start_page(chapters, pdf: str) -> str:
    cover = (GUIDE / "cover.html").read_text(encoding="utf-8")
    display = re.search(r'<g transform="translate\(250 560\)">(.*?)</g>\s*<!-- The word', cover, re.S)
    if not display:
        raise SystemExit("cover.html: make.py can't find the picture of the display")
    drawing = ('<svg viewBox="-192 -20 690 400" fill="none" role="img" aria-label="The Studio window: a toolbox, a canvas with a screen on it, and properties">'
               f"{display.group(1)}</svg>")
    out, part = [], None
    for c in chapters:
        if c.part != part:
            out.append(("</ol></section>" if part is not None else "") + f"<section><h2>{part_name(c.part)}</h2><ol>")
            part = c.part
        out.append(f'<li><a href="{page_of(c)}"><span class="num">{c.label}</span><span>{c.title}</span></a></li>')
    content = f'''<div class="hero"><div><h1>The mUI Studio Guide</h1><p>{ABOUT}</p>
<a class="download" href="{pdf}" download>Download the PDF</a></div>{drawing}</div>
<ul class="ways"><li><a href="get-started.html"><b>Build and start it</b><span>Get Studio running on Windows or Linux, and open the example.</span></a></li>
<li><a href="export.html"><b>Put it on your device</b><span>Export a project as C code, and compile it into your firmware.</span></a></li>
<li><a href="shortcuts.html"><b>Look something up</b><span>Every key and mouse action, or search every heading and table.<span class="keys"> Press <kbd>/</kbd> on any page.</span></span></a></li></ul>
<p class="library">For the library that Studio draws with, read <a href="{LIBRARY}">the mUI library guide</a>.</p>
<div class="all">{"".join(out)}</ol></section></div>'''
    return frame("The mUI Studio Guide", ABOUT, "", content, chapters, pdf, None, "start")


# --- The folder ---------------------------------------------------------------------

def save(path: Path, data: bytes) -> None:
    """Writes a file in place. On Windows, a server or a virus scanner can hold it for a moment."""
    if path.exists() and path.read_bytes() == data:
        return
    for _ in range(40):
        try:
            path.write_bytes(data)
            return
        except PermissionError:
            time.sleep(0.25)
    raise SystemExit(f"{path} is in use by another program")


def check(files: dict[str, bytes], problem) -> None:
    """Finds what a browser would only show to a reader: doubled ids, dead links, and colors without a dark form."""
    pages = {name: data.decode("utf-8") for name, data in files.items() if name.endswith(".html")}
    ids = {name: re.findall(r'\sid="([^"]+)"', text) for name, text in pages.items()}
    for name, found in ids.items():
        for twice in {i for i in found if found.count(i) > 1}:
            problem(name, f"the id {twice} is there twice")
        for link in re.findall(r'<[^<>]*?\s(?:href|src)="([^"]+)"', pages[name]):
            if re.match(r"https?:|data:", link):
                continue
            target, _, anchor = html.unescape(link).partition("#")
            target = target or name
            if target not in files or (anchor and anchor not in ids.get(target, ())):
                problem(name, f"the link {link} goes nowhere")
    for _, _, link, _ in json.loads(files["search.js"].decode("utf-8").partition("=")[2].rstrip(";\n")):
        target, _, anchor = link.partition("#")
        if anchor and anchor not in ids[target]:
            problem("search.js", f"the link {link} goes nowhere")
    style = files["site.css"].decode("utf-8").lower()
    for name, text in pages.items():
        for drawing in re.findall(r'<div class="picture">(<svg.*?</svg>)', text, re.S):
            for kind, color in set(re.findall(r'\b(fill|stroke)="(#[0-9a-f]+)"', drawing.lower())):
                if f'[{kind}="{color}"]' not in style:
                    problem(name, f"site.css has no dark form of {kind} {color}")


def write(chapters, folder: Path, pdf: Path, problem) -> None:
    names = [page_of(c) for c in chapters]
    if len(set(names)) != len(names) or {"index.html", "404.html"} & set(names):
        problem("order.txt", "two chapters would have the same page")
    files: dict[str, bytes] = {}
    entries: list[list[str]] = []
    used: dict[str, Path] = {}
    for n, c in enumerate(chapters):
        body = web_body(c, chapters, used, problem)
        entries += search_entries(c, body)
        files[names[n]] = chapter_page(chapters, n, body, pdf.name).encode("utf-8")
    files["index.html"] = start_page(chapters, pdf.name).encode("utf-8")
    lost = ('<article><header><h1>There is no such page</h1></header>'
            "<p>The address may be old. Pick a chapter from the menu, or press <kbd>/</kbd> to search.</p></article>")
    # GitHub shows this page at any wrong address, so its links need a fixed start.
    files["404.html"] = frame("Page not found - The mUI Studio Guide", ABOUT, "404.html", lost, chapters, pdf.name, None, "chapter",
                              f'<base href="{ADDRESS}">').encode("utf-8")
    index = json.dumps(entries, ensure_ascii=False, separators=(",", ":"))
    files["search.js"] = f"window.searchIndex={index};\n".encode("utf-8")
    for name in ("site.css", "site.js"):
        files[name] = (HERE / name).read_bytes()
    for name, source in used.items():
        files[f"images/{name}"] = source.read_bytes()
    if pdf.exists():
        files[pdf.name] = pdf.read_bytes()
    else:
        problem(pdf.name, "is missing, so the link to it goes nowhere")
    check(files, problem)
    (folder / "images").mkdir(parents=True, exist_ok=True)
    for name, data in files.items():
        save(folder / name, data)
    for old in [*folder.glob("*"), *(folder / "images").glob("*")]:  # pages of chapters that are gone
        if old.is_file() and old.relative_to(folder).as_posix() not in files:
            old.unlink(missing_ok=True)
    print(f"{folder / 'index.html'}: {len(names) + 2} pages, {len(entries)} entries in the search, "
          f"{sum(map(len, files.values())) / 1e6:.1f} MB")
